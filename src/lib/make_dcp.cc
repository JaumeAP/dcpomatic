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
#include "environment_info.h"
#include "film.h"
#include "frame_rate_change.h"
#include "job_manager.h"
#include "make_dcp.h"
#include "video_content.h"
#include <dcp/reel.h>
#include <algorithm>
#include <stdexcept>

#include "i18n.h"


using std::dynamic_pointer_cast;
using std::list;
using std::make_shared;
using std::runtime_error;
using std::shared_ptr;
using std::string;
using std::vector;
using namespace dcpomatic;


/** Check that the picture and sound of a film do not have a hole left by a DCP that has some reel with no picture or no sound.
 *  Such a DCP can be used if other content fills the hole, or if the reel is trimmed out.
 */
static
void
check_incomplete_dcps(shared_ptr<const Film> film)
{
	struct Hole
	{
		size_t content_index;
		DCPTimePeriod period;
	};

	auto const content = film->content();

	vector<Hole> no_picture;
	vector<Hole> no_sound;
	list<DCPTimePeriod> sound;

	for (size_t i = 0; i < content.size(); ++i) {
		auto const period = content[i]->period(film);
		auto const has_sound = content[i]->has_mapped_audio();
		auto dcp = dynamic_pointer_cast<const DCPContent>(content[i]);

		vector<shared_ptr<dcp::Reel>> reels;
		if (dcp) {
			try {
				reels = DCPDecoder(film, dcp, false, false, {}).reels();
			} catch (...) {
				/* The DCP can't be read, perhaps because it has changed; the transcode job will deal with that */
			}
		}

		if (reels.empty()) {
			if (has_sound) {
				sound.push_back(period);
			}
			continue;
		}

		FrameRateChange const frc(film, content[i]);
		auto from = content[i]->position() - DCPTime(content[i]->trim_start(), frc);
		for (auto reel: reels) {
			auto const to = from + DCPTime::from_frames(llrint(reel->duration() * frc.factor()), film->video_frame_rate());
			if (auto const used = DCPTimePeriod(from, to).overlap(period)) {
				if (dcp->video->use() && !reel->main_picture()) {
					no_picture.push_back({i, *used});
				}
				if (has_sound) {
					if (reel->main_sound()) {
						sound.push_back(*used);
					} else {
						no_sound.push_back({i, *used});
					}
				}
			}
			from = to;
		}
	}

	auto filled = [film](DCPTimePeriod hole, list<DCPTimePeriod> const& periods) {
		auto const left = subtract(hole, periods);
		return std::all_of(left.begin(), left.end(), [film](DCPTimePeriod period) { return period.duration() < DCPTime::from_frames(1, film->video_frame_rate()); });
	};

	for (auto const& hole: no_picture) {
		/* Where videos overlap Player uses the last one, except with separate left and right eyes */
		list<DCPTimePeriod> picture;
		for (auto i = hole.content_index + 1; i < content.size(); ++i) {
			auto video = content[i]->video;
			if (video && video->use() && video->frame_type() != VideoFrameType::THREE_D_LEFT && video->frame_type() != VideoFrameType::THREE_D_RIGHT) {
				picture.push_back(content[i]->period(film));
			}
		}
		if (!filled(hole.period, picture)) {
			throw runtime_error(_("Some of your content is a DCP that has a reel with no picture.  Put other content over that reel, or trim it, before making a DCP."));
		}
	}

	for (auto const& hole: no_sound) {
		if (!filled(hole.period, sound)) {
			throw runtime_error(_("Some of your content is a DCP that has a reel with no sound.  Put other content with sound at that reel, or trim it, before making a DCP."));
		}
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

