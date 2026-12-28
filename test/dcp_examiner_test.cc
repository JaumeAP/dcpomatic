/*
    Copyright (C) 2024 Carl Hetherington <cth@carlh.net>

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


#include "lib/audio_content.h"
#include "lib/audio_mapping.h"
#include "lib/constants.h"
#include "lib/content_factory.h"
#include "lib/dcp_content.h"
#include "lib/dcp_decoder.h"
#include "lib/dcp_examiner.h"
#include "lib/film.h"
#include "lib/ffmpeg_content.h"
#include "lib/image.h"
#include "lib/make_dcp.h"
#include "lib/player.h"
#include "lib/player_video.h"
#include "lib/ratio.h"
#include "lib/transcode_job.h"
#include "lib/video_content.h"
#include "lib/video_decoder.h"
#include "test.h"
#include <dcp/atmos_asset.h>
#include <dcp/cpl.h>
#include <dcp/dcp.h>
#include <dcp/reel.h>
#include <dcp/reel_atmos_asset.h>
#include <dcp/reel_markers_asset.h>
#include <dcp/reel_picture_asset.h>
#include <dcp/reel_smpte_text_asset.h>
#include <dcp/reel_sound_asset.h>
#include <dcp/smpte_text_asset.h>
#include <dcp/types.h>
#include <dcp/util.h>
#include <boost/algorithm/string/regex.hpp>
#include <boost/test/unit_test.hpp>
#include <set>


using std::make_shared;
using std::shared_ptr;
using std::string;
using std::vector;


BOOST_AUTO_TEST_CASE(check_examine_vfs)
{
	auto image = content_factory("test/data/scope_red.png")[0];
	auto ov = new_test_film("check_examine_vfs_ov", { image });
	ov->set_container(Ratio::from_id("239"));
	make_and_verify_dcp(ov);

	auto ov_dcp = make_shared<DCPContent>(ov->dir(ov->dcp_name()));
	auto second_reel = content_factory("test/data/scope_red.png")[0];
	auto vf = new_test_film("check_examine_vfs_vf", { ov_dcp, second_reel });
	vf->set_container(Ratio::from_id("239"));
	vf->set_reel_type(ReelType::BY_VIDEO_CONTENT);
	ov_dcp->set_reference_video(true);
	make_and_verify_dcp(vf, { dcp::VerificationNote::Code::EXTERNAL_ASSET }, false);

	auto vf_dcp = make_shared<DCPContent>(vf->dir(vf->dcp_name()));
	DCPExaminer examiner(vf_dcp, false);
}



/** Unlabelled HI is mapped for an imported DCP of 8 or fewer channels, but not for one of more */
BOOST_AUTO_TEST_CASE(dcp_default_mapping_channel_count_test)
{
	auto hi_mapped = [](int channels) {
		auto const name = fmt::format("dcp_default_mapping_{}_channels", channels);
		auto source = make_shared<FFmpegContent>("test/data/L.wav");
		auto ov = new_test_film(name + "_ov", { source });
		ov->set_audio_channels(channels);
		AudioMapping mapping(1, MAX_DCP_AUDIO_CHANNELS);
		mapping.set(0, dcp::Channel::CENTRE, 1);
		source->audio->set_mapping(mapping);
		make_and_verify_dcp(ov, { dcp::VerificationNote::Code::MISSING_CPL_METADATA });

		auto dcp = make_shared<DCPContent>(ov->dir(ov->dcp_name()));
		auto copy = new_test_film(name + "_copy", { dcp });
		auto const map = dcp->audio->stream()->mapping();
		bool mapped = false;
		for (int output = 0; output < map.output_channels(); ++output) {
			if (map.get(static_cast<int>(dcp::Channel::HI), output) > 0) {
				mapped = true;
			}
		}
		return mapped;
	};

	BOOST_CHECK(hi_mapped(8));
	BOOST_CHECK(!hi_mapped(12));
}


/** HI and VI are mapped by default for an imported DCP only if the DCP has those channels */
BOOST_AUTO_TEST_CASE(dcp_default_mapping_hi_vi_test)
{
	auto check = [](string name, vector<dcp::Channel> extra, bool hi, bool vi) {
		auto source = make_shared<FFmpegContent>("test/data/L.wav");
		auto ov = new_test_film(name + "_ov", { source });
		ov->set_audio_channels(16);
		AudioMapping mapping(1, MAX_DCP_AUDIO_CHANNELS);
		mapping.set(0, dcp::Channel::CENTRE, 1);
		for (auto channel: extra) {
			mapping.set(0, channel, 1);
		}
		source->audio->set_mapping(mapping);
		make_and_verify_dcp(ov, { dcp::VerificationNote::Code::MISSING_CPL_METADATA });

		auto dcp = make_shared<DCPContent>(ov->dir(ov->dcp_name()));
		auto copy = new_test_film(name + "_copy", { dcp });

		auto mapped = [dcp](dcp::Channel channel) {
			auto const map = dcp->audio->stream()->mapping();
			for (int output = 0; output < map.output_channels(); ++output) {
				if (map.get(static_cast<int>(channel), output) > 0) {
					return true;
				}
			}
			return false;
		};

		BOOST_CHECK_EQUAL(mapped(dcp::Channel::HI), hi);
		BOOST_CHECK_EQUAL(mapped(dcp::Channel::VI), vi);

		/* Exactly the channels that the DCP has are mapped: 5.1 and any extras */
		std::set<int> expected = { 0, 1, 2, 3, 4, 5 };
		for (auto channel: extra) {
			expected.insert(static_cast<int>(channel));
		}
		for (int channel = 0; channel < MAX_DCP_AUDIO_CHANNELS; ++channel) {
			BOOST_CHECK_MESSAGE(mapped(static_cast<dcp::Channel>(channel)) == (expected.find(channel) != expected.end()), "channel " << channel);
		}

		/* ... and so the automatic ISDCF name of the copy only has -HI and -VI if the original did */
		copy->set_audio_channels(16);
		auto const isdcf_name = copy->isdcf_name(false);
		BOOST_CHECK_EQUAL(isdcf_name.find("-HI") != string::npos, hi);
		BOOST_CHECK_EQUAL(isdcf_name.find("-VI") != string::npos, vi);
		/* The basic channels are always mapped */
		BOOST_CHECK(mapped(dcp::Channel::CENTRE));
	};

	check("dcp_default_mapping_none", {}, false, false);
	check("dcp_default_mapping_hi", { dcp::Channel::HI }, true, false);
	check("dcp_default_mapping_vi", { dcp::Channel::VI }, false, true);
	check("dcp_default_mapping_both", { dcp::Channel::HI, dcp::Channel::VI }, true, true);
	check("dcp_default_mapping_rear", { dcp::Channel::BSL, dcp::Channel::BSR }, false, false);
}


/** DCPs with a reel that has no picture, or with sound in only some reels, can be imported and played, but no DCP
 *  can be made from them until what is missing has been filled in.
 */
BOOST_AUTO_TEST_CASE(incomplete_reels_test)
{
	auto picture = content_factory("test/data/flat_red.png")[0];
	auto film = new_test_film("incomplete_reels_test", { picture });
	picture->video->set_length(24);
	make_and_verify_dcp(film);

	auto const source_dir = film->dir(film->dcp_name());
	dcp::DCP source(source_dir);
	source.read();
	BOOST_REQUIRE_EQUAL(source.cpls().size(), 1U);
	BOOST_REQUIRE_EQUAL(source.cpls()[0]->reels().size(), 1U);
	auto complete = source.cpls()[0]->reels()[0];

	boost::filesystem::copy_file("test/data/atmos_0.mxf", source_dir / "atmos.mxf");
	auto atmos_only = make_shared<dcp::Reel>();
	atmos_only->add(make_shared<dcp::ReelAtmosAsset>(make_shared<dcp::AtmosAsset>(source_dir / "atmos.mxf"), 0));
	auto markers_only = make_shared<dcp::Reel>();
	auto markers = make_shared<dcp::ReelMarkersAsset>(dcp::Fraction(24, 1));
	markers->set(dcp::Marker::FFOC, dcp::Time(0, 0, 0, 1, 24));
	markers_only->add(markers);
	auto text = make_shared<dcp::SMPTETextAsset>();
	text->write(source_dir / "text.mxf");
	auto text_only = make_shared<dcp::Reel>();
	text_only->add(make_shared<dcp::ReelSMPTETextAsset>(dcp::TextType::OPEN_SUBTITLE, text, dcp::Fraction(24, 1), 24, 0));
	auto sound_only = make_shared<dcp::Reel>();
	sound_only->add(complete->main_sound());
	auto picture_only = make_shared<dcp::Reel>();
	picture_only->add(complete->main_picture());

	/* Write a CPL with the given reels and import it */
	auto import = [source_dir](vector<shared_ptr<dcp::Reel>> reels, boost::optional<boost::filesystem::path> other_dir = {}) {
		auto const dir = other_dir.get_value_or(source_dir);
		auto cpl = make_shared<dcp::CPL>("Reels", dcp::ContentKind::TEST, dcp::Standard::SMPTE);
		for (auto reel: reels) {
			cpl->add(reel);
		}
		for (auto const& i: boost::filesystem::directory_iterator(dir)) {
			if (i.path().extension() == ".xml") {
				boost::filesystem::remove(i.path());
			}
		}
		dcp::DCP dcp(dir);
		dcp.add(cpl);
		dcp.write_xml();
		return make_shared<DCPContent>(dir);
	};

	auto play = [](shared_ptr<Film> film) {
		Player player(film, Image::Alignment::COMPACT, false);
		int video = 0;
		player.Video.connect([&video](shared_ptr<PlayerVideo>, dcpomatic::DCPTime) { ++video; });
		while (!player.pass()) {}
		return video;
	};

	/* Return the error from trying to make a DCP, or an empty string */
	auto make = [](shared_ptr<Film> film) -> string {
		try {
			make_dcp(film, TranscodeJob::ChangedBehaviour::IGNORE);
		} catch (std::runtime_error& e) {
			return e.what();
		}
		BOOST_REQUIRE(!wait_for_jobs());
		return {};
	};

	string const no_picture = "Some of your content is a DCP that has a reel with no picture.  Before making a DCP, trim that reel and put other content in its place.";
	string const no_sound = "Some of your content is a DCP that has a reel with no sound.  Before making a DCP, put other content with sound at that reel, or trim it.";

	auto check = [&](string name, vector<shared_ptr<dcp::Reel>> reels, int frames, string error) {
		BOOST_TEST_CONTEXT(name) {
			auto film = new_test_film("incomplete_reels_test_" + name, { import(reels) });
			BOOST_CHECK_EQUAL(play(film), frames);
			BOOST_CHECK_EQUAL(make(film), error);
		}
	};

	check("complete", { complete, complete }, 48, "");
	/* No sound at all is allowed */
	check("no_sound_at_all", { picture_only, picture_only }, 48, "");
	check("atmos_first", { atmos_only, complete }, 264, no_picture);
	check("text_first", { text_only, complete }, 48, no_picture);
	check("markers_last", { complete, markers_only }, 24 + markers->actual_duration(), no_picture);
	check("sound_last", { complete, sound_only }, 48, no_picture);
	check("no_sound_first", { picture_only, complete }, 48, no_sound);
	check("no_sound_last", { complete, picture_only }, 48, no_sound);

	/* Atmos that is shorter than its reel would put later Atmos out of sync */
	auto short_atmos = make_shared<dcp::ReelAtmosAsset>(make_shared<dcp::AtmosAsset>(source_dir / "atmos.mxf"), 0);
	short_atmos->set_duration(12);
	auto with_short_atmos = make_shared<dcp::Reel>();
	with_short_atmos->add(complete->main_picture());
	with_short_atmos->add(complete->main_sound());
	with_short_atmos->add(short_atmos);
	string const short_atmos_error = "Some of your content is a DCP that has a reel with Atmos that is shorter than the reel.  Before making a DCP, put other Atmos content there, or trim that part of the reel.";
	check("short_atmos", {with_short_atmos, with_short_atmos}, 48, short_atmos_error);
	auto trimmed_atmos = import({with_short_atmos});
	auto trimmed_atmos_film = new_test_film("incomplete_reels_test_trimmed_atmos", { trimmed_atmos });
	trimmed_atmos->set_trim_end(dcpomatic::ContentTime::from_frames(11, 24));
	BOOST_CHECK_EQUAL(make(trimmed_atmos_film), short_atmos_error);
	trimmed_atmos->set_trim_end(dcpomatic::ContentTime::from_frames(12, 24));
	BOOST_CHECK_EQUAL(make(trimmed_atmos_film), "");

	/* Trim the bad reel out */
	auto trimmed = import({complete, sound_only});
	auto trimmed_film = new_test_film("incomplete_reels_test_trimmed", { trimmed });
	trimmed->set_trim_end(dcpomatic::ContentTime::from_frames(23, 24));
	BOOST_CHECK_EQUAL(make(trimmed_film), no_picture);
	trimmed->set_trim_end(dcpomatic::ContentTime::from_frames(24, 24));
	BOOST_CHECK_EQUAL(make(trimmed_film), "");

	/* Trim a bad first reel and put something else in its place.  That reel has markers, which are shorter than its sound */
	auto sound_and_markers = make_shared<dcp::Reel>();
	sound_and_markers->add(complete->main_sound());
	sound_and_markers->add(markers);
	check("sound_and_markers_first", {sound_and_markers, complete}, 48, no_picture);
	auto bad_first = import({sound_and_markers, complete});
	auto first_picture = content_factory("test/data/flat_red.png")[0];
	auto first_film = new_test_film("incomplete_reels_test_fill_first", { bad_first, first_picture });
	first_film->set_sequence(false);
	bad_first->set_trim_start(dcpomatic::ContentTime::from_frames(24, 24));
	bad_first->set_position(first_film, dcpomatic::DCPTime::from_frames(24, 24));
	first_picture->video->set_length(24);
	first_picture->set_position(first_film, dcpomatic::DCPTime());
	BOOST_CHECK_EQUAL(make(first_film), "");

	/* The sound of a DCP lasts as long as its reels, or a fade out would come too early */
	DCPExaminer gap(import({complete, picture_only, complete}), false);
	BOOST_CHECK_EQUAL(gap.audio_length(), 3 * 48000);
	BOOST_CHECK_EQUAL(gap.video_length(), 3 * 24);

	/* A DCP at twice the rate of the film, with reels that have an odd number of frames */
	auto fast = content_factory("test/data/flat_red.png")[0];
	auto fast_film = new_test_film("incomplete_reels_test_fast_source", { fast });
	fast_film->set_video_frame_rate(48);
	fast->video->set_length(49);
	make_dcp(fast_film, TranscodeJob::ChangedBehaviour::IGNORE);
	BOOST_REQUIRE(!wait_for_jobs());
	dcp::DCP fast_dcp(fast_film->dir(fast_film->dcp_name()));
	fast_dcp.read();
	auto const fast_reel = fast_dcp.cpls()[0]->reels()[0];
	BOOST_REQUIRE_EQUAL(fast_reel->duration(), 49);
	auto fast_sound_only = make_shared<dcp::Reel>();
	fast_sound_only->add(fast_reel->main_sound());
	auto fast_content = import({fast_reel, fast_reel, fast_reel, fast_reel, fast_sound_only}, fast_dcp.directory());
	auto slow_film = new_test_film("incomplete_reels_test_slow", { fast_content });
	slow_film->set_video_frame_rate(24);
	BOOST_CHECK_EQUAL(make(slow_film), no_picture);
	fast_content->set_trim_end(dcpomatic::ContentTime::from_frames(49, 48));
	BOOST_CHECK_EQUAL(make(slow_film), "");

	/* Fill in the picture */
	auto bad_picture = import({complete, sound_only});
	auto new_picture = content_factory("test/data/flat_red.png")[0];
	auto picture_film = new_test_film("incomplete_reels_test_fill_picture", { bad_picture, new_picture });
	picture_film->set_sequence(false);
	new_picture->video->set_length(23);
	new_picture->set_position(picture_film, dcpomatic::DCPTime::from_frames(24, 24));
	BOOST_CHECK_EQUAL(make(picture_film), no_picture);
	new_picture->video->set_length(24);
	/* Referring to the DCP would leave the hole there */
	string why_not;
	BOOST_CHECK(!bad_picture->can_reference_video(picture_film, why_not));
	BOOST_CHECK_EQUAL(make(picture_film), "");
	dcp::DCP mended(picture_film->dir(picture_film->dcp_name()));
	mended.read();
	BOOST_REQUIRE_EQUAL(mended.cpls().size(), 1U);
	for (auto reel: mended.cpls()[0]->reels()) {
		BOOST_CHECK(reel->main_picture());
		BOOST_CHECK(reel->main_sound());
	}

	/* Fill in the sound */
	auto bad_sound = import({complete, picture_only});
	auto new_sound = content_factory("test/data/sine_16_48_220_10.wav")[0];
	auto sound_film = new_test_film("incomplete_reels_test_fill_sound", { bad_sound, new_sound });
	sound_film->set_sequence(false);
	BOOST_REQUIRE(new_sound->length_after_trim(sound_film) >= dcpomatic::DCPTime::from_seconds(1));
	new_sound->set_position(sound_film, dcpomatic::DCPTime::from_seconds(1));
	BOOST_CHECK_EQUAL(make(sound_film), "");

	/* A DCP with only text can be imported, but not used to make another DCP */
	auto text_film = new_test_film("incomplete_reels_test_text", { import({text_only}), content_factory("test/data/flat_red.png")[0] });
	play(text_film);
	BOOST_CHECK_EQUAL(make(text_film), "Some of your content is a DCP with no picture");
}


/** A DCP carries on using its CPL until another one has been examined and accepted */
BOOST_AUTO_TEST_CASE(change_cpl_test)
{
	auto picture = content_factory("test/data/flat_red.png")[0];
	auto film = new_test_film("change_cpl_test", { picture });
	picture->video->set_length(24);
	make_and_verify_dcp(film);

	auto const dir = film->dir(film->dcp_name());
	auto dcp_content = make_shared<DCPContent>(dir);
	auto film2 = new_test_film("change_cpl_test2", { dcp_content });

	dcp::DCP dcp(dir);
	dcp.read();
	BOOST_REQUIRE_EQUAL(dcp.cpls().size(), 1U);
	auto reel = dcp.cpls()[0]->reels()[0];
	auto picture_only = make_shared<dcp::Reel>();
	picture_only->add(reel->main_picture());

	auto add_cpl = [&dcp](vector<shared_ptr<dcp::Reel>> reels) {
		auto cpl = make_shared<dcp::CPL>("Reels", dcp::ContentKind::TEST, dcp::Standard::SMPTE);
		for (auto i: reels) {
			cpl->add(i);
		}
		dcp.add(cpl);
		return cpl->id();
	};

	auto text = make_shared<dcp::SMPTETextAsset>();
	text->write(dir / "text.mxf");
	auto text_only = make_shared<dcp::Reel>();
	text_only->add(make_shared<dcp::ReelSMPTETextAsset>(dcp::TextType::OPEN_SUBTITLE, text, dcp::Fraction(24, 1), 24, 0));

	auto const good = dcp.cpls()[0]->id();
	auto const another = add_cpl({reel, reel});
	auto const refused = vector<string>{
		add_cpl({picture_only}),
		add_cpl({text_only})
	};
	dcp.write_xml();

	int changes = 0;
	dcp_content->Change.connect([&changes](ChangeType type, int property, bool) {
		if (type == ChangeType::DONE && property == DCPContentProperty::CPL) {
			++changes;
		}
	});

	auto play = [film2](int frames) {
		Player player(film2, Image::Alignment::COMPACT, false);
		int video = 0;
		player.Video.connect([&video](shared_ptr<PlayerVideo> frame, dcpomatic::DCPTime) {
			/* It must be from the DCP, not black to fill a gap */
			BOOST_CHECK(frame->has_j2k());
			++video;
		});
		while (!player.pass()) {}
		BOOST_CHECK_EQUAL(video, frames);
	};

	for (auto const& id: refused) {
		dcp_content->set_cpl(id);
		BOOST_CHECK_EQUAL(dcp_content->cpl().get_value_or(""), good);
		play(24);
		BOOST_CHECK_THROW(dcp_content->examine({}, false), DCPError);
		BOOST_CHECK_EQUAL(dcp_content->cpl().get_value_or(""), good);
		play(24);
		/* The refused CPL has been forgotten */
		dcp_content->examine({}, false);
		BOOST_CHECK_EQUAL(dcp_content->cpl().get_value_or(""), good);
	}

	dcp_content->set_cpl(another);
	dcp_content->examine({}, false);
	BOOST_CHECK_EQUAL(dcp_content->cpl().get_value_or(""), another);
	BOOST_CHECK_EQUAL(changes, 1);
	play(48);
}


/** Play a DCP whose CPL does not give the <Duration> of its assets, which is optional */
BOOST_AUTO_TEST_CASE(play_dcp_with_no_duration_test)
{
	auto picture = content_factory("test/data/flat_red.png")[0];
	auto film = new_test_film("play_dcp_with_no_duration_test", { picture });
	picture->video->set_length(24);
	make_and_verify_dcp(film);

	auto const dir = film->dir(film->dcp_name());
	auto const cpl = find_file(dir, "cpl_");
	auto xml = dcp::file_to_string(cpl);
	boost::algorithm::erase_all_regex(xml, boost::regex("<Duration>[0-9]+</Duration>"));
	dcp::write_string_to_file(xml, cpl);

	auto content = make_shared<DCPContent>(dir);
	auto film2 = new_test_film("play_dcp_with_no_duration_test2", { content });
	/* Look at the decoder, as Player would repeat the last frame to fill a gap at the end */
	DCPDecoder decoder(film2, content, false, false, {});
	int video = 0;
	decoder.video->Data.connect([&video](ContentVideo) { ++video; });
	while (!decoder.pass()) {}
	BOOST_CHECK_EQUAL(video, 24);
}
