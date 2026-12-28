/*
    Copyright (C) 2021 Carl Hetherington <cth@carlh.net>

    This file is part of DCP-o-matic.

    DCP-o-matic is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    DCP-o-matic is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with DCP-o-matic.  If not, see <http://www.gnu.org/licenses/>.

*/


#include "audio_content.h"
#include "config.h"
#include "dcp_content.h"
#include "dcp_decoder.h"
#include "dcp_film_encoder.h"
#include "dcp_transcode_job.h"
#include "dcpomatic_log.h"
#include "dcpomatic_time_coalesce.h"
#include "environment_info.h"
#include "film.h"
#include "frame_rate_change.h"
#include "job_manager.h"
#include "make_dcp.h"
#include "util.h"
#include "video_content.h"
#include <dcp/reel.h>
#include <dcp/reel_atmos_asset.h>
#include <stdexcept>

#include "i18n.h"


using std::dynamic_pointer_cast;
using std::list;
using std::make_shared;
using std::runtime_error;
using std::shared_ptr;
using std::string;
using namespace dcpomatic;


/** Check that the picture and sound of a film do not have a hole left by a DCP that has some reel with no picture or no sound.
 *  Such a DCP can be used if other content fills the hole, or if the reel is trimmed out.  The same goes for Atmos that is
 *  shorter than its reel, as all the Atmos after it would be early in the new DCP.  Any DCP in the film must have video.
 */
static
void
check_incomplete_dcps(shared_ptr<const Film> film)
{
	auto check = [film](DCPTimePeriod hole, list<DCPTimePeriod> filled, string error) {
		filled.sort([](DCPTimePeriod const& a, DCPTimePeriod const& b) { return a.from < b.from; });
		for (auto left: subtract(hole, coalesce(filled))) {
			if (left.duration() >= DCPTime::from_frames(1, film->video_frame_rate())) {
				throw runtime_error(error);
			}
		}
	};

	list<DCPTimePeriod> picture;
	list<DCPTimePeriod> atmos;
	list<DCPTimePeriod> sound;
	list<DCPTimePeriod> no_sound;

	/* Go backwards, as where videos overlap Player uses the last one */
	auto const content = film->content();
	for (auto i = content.rbegin(); i != content.rend(); ++i) {
		auto const period = (*i)->period(film);
		auto const has_sound = (*i)->has_mapped_audio();

		if (auto dcp = dynamic_pointer_cast<const DCPContent>(*i)) {
			FrameRateChange const frc(film, *i);
			auto const start = dcp->position() - DCPTime(dcp->trim_start(), frc);
			auto time = [film, start, frc](int64_t frames) {
				return start + DCPTime::from_frames(llrint(frames * frc.factor()), film->video_frame_rate());
			};
			int64_t frames = 0;
			auto from = start;
			/* Round from the start, as DCPContent::full_length() does, so that errors do not add up over the reels */
			for (auto reel: DCPDecoder(film, dcp, false, false, {}).reels()) {
				if (reel->atmos() && !dcp->reference_atmos()) {
					auto const atmos_to = time(frames + reel->atmos()->actual_duration());
					if (auto const hole = DCPTimePeriod(atmos_to, time(frames + reel_length(reel))).overlap(period)) {
						check(*hole, atmos, _("Some of your content is a DCP that has a reel with Atmos that is shorter than the reel.  Before making a DCP, trim the part of that reel that has no Atmos."));
					}
				}
				frames += reel_length(reel);
				auto const to = time(frames);
				if (auto const used = DCPTimePeriod(from, to).overlap(period)) {
					if (dcp->video->use() && !reel->main_picture()) {
						/* Content put over the first reel may be sorted before the DCP, and so not be seen; hence the advice to trim */
						check(*used, picture, _("Some of your content is a DCP that has a reel with no picture.  Before making a DCP, trim that reel and put other content in its place."));
					}
					if (has_sound) {
						(reel->main_sound() ? sound : no_sound).push_back(*used);
					}
				}
				from = to;
			}
		} else if (has_sound) {
			sound.push_back(period);
		}

		if ((*i)->video && (*i)->video->hides_earlier_video()) {
			picture.push_back(period);
		}
		if ((*i)->atmos) {
			atmos.push_back(period);
		}
	}

	for (auto const& hole: no_sound) {
		check(hole, sound, _("Some of your content is a DCP that has a reel with no sound.  Before making a DCP, put other content with sound at that reel, or trim it."));
	}
}


/** Add suitable Job to the JobManager to create a DCP for a Film */
shared_ptr<TranscodeJob>
make_dcp(shared_ptr<Film> film, TranscodeJob::ChangedBehaviour behaviour)
{
	if (film->dcp_name().find("/") != string::npos) {
		throw BadSettingError(_("name"), _("Cannot contain slashes"));
	}

	if (film->content().empty()) {
		throw runtime_error(_("You must add some content to the DCP before creating it"));
	}

	if (film->length() == dcpomatic::DCPTime()) {
		throw runtime_error(_("The DCP is empty, perhaps because all the content has zero length."));
	}

	if (film->dcp_content_type() == nullptr) {
		throw MissingSettingError(_("content type"));
	}

	if (film->name().empty()) {
		film->set_name("DCP");
	}

	for (auto i: film->content()) {
		if (!paths_exist(i->paths())) {
			throw runtime_error(_("Some of your content is missing"));
		}
		auto dcp = dynamic_pointer_cast<const DCPContent>(i);
		if (dcp && dcp->needs_kdm()) {
			throw runtime_error(_("Some of your content needs a KDM"));
		}
		if (dcp && dcp->needs_assets()) {
			throw runtime_error(_("Some of your content needs an OV"));
		}
		if (dcp && !dcp->video) {
			throw runtime_error(_("Some of your content is a DCP with no picture"));
		}
	}

	check_incomplete_dcps(film);

	film->set_isdcf_date_today();

	for (auto info: environment_info()) {
		LOG_GENERAL(info);
	}

	for (auto content: film->content()) {
		LOG_GENERAL("Content: {}", content->technical_summary());
	}
	LOG_GENERAL("DCP video rate {} fps", film->video_frame_rate());
	LOG_GENERAL("Video bit rate {}", film->video_bit_rate(film->video_encoding()));

	auto tj = make_shared<DCPTranscodeJob>(film, behaviour);
	tj->set_encoder(make_shared<DCPFilmEncoder>(film, tj));
	JobManager::instance()->add(tj);

	return tj;
}

