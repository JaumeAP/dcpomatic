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


/** DCPs with a reel that has no picture, or with sound in only some reels, are refused */
BOOST_AUTO_TEST_CASE(dcp_examiner_incomplete_reels_test)
{
	auto picture = content_factory("test/data/flat_red.png")[0];
	auto film = new_test_film("dcp_examiner_incomplete_reels_test", { picture });
	picture->video->set_length(24);
	make_and_verify_dcp(film);

	auto const dir = film->dir(film->dcp_name());
	dcp::DCP source(dir);
	source.read();
	BOOST_REQUIRE_EQUAL(source.cpls().size(), 1U);
	BOOST_REQUIRE_EQUAL(source.cpls()[0]->reels().size(), 1U);
	auto complete = source.cpls()[0]->reels()[0];

	boost::filesystem::copy_file("test/data/atmos_0.mxf", dir / "atmos.mxf");
	auto atmos_only = make_shared<dcp::Reel>();
	atmos_only->add(make_shared<dcp::ReelAtmosAsset>(make_shared<dcp::AtmosAsset>(dir / "atmos.mxf"), 0));
	auto markers_only = make_shared<dcp::Reel>();
	auto markers = make_shared<dcp::ReelMarkersAsset>(dcp::Fraction(24, 1));
	markers->set(dcp::Marker::FFOC, dcp::Time(0, 0, 0, 1, 24));
	markers_only->add(markers);
	auto sound_only = make_shared<dcp::Reel>();
	sound_only->add(complete->main_sound());
	auto picture_only = make_shared<dcp::Reel>();
	picture_only->add(complete->main_picture());

	/* Write a CPL with the given reels and return the error from examining it, or an empty string */
	auto examine = [dir](vector<shared_ptr<dcp::Reel>> reels) -> string {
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
		try {
			DCPExaminer examiner(make_shared<DCPContent>(dir), false);
		} catch (DCPError& e) {
			return e.what();
		}
		return {};
	};

	string const no_picture = "This DCP has a reel with no picture, so it cannot be used.";
	string const some_sound = "This DCP has sound in only some of its reels, so it cannot be used.";

	BOOST_CHECK_EQUAL(examine({complete, complete}), "");
	/* No sound at all is allowed */
	BOOST_CHECK_EQUAL(examine({picture_only, picture_only}), "");
	BOOST_CHECK_EQUAL(examine({atmos_only, complete}), no_picture);
	BOOST_CHECK_EQUAL(examine({complete, sound_only}), no_picture);
	BOOST_CHECK_EQUAL(examine({markers_only}), no_picture);
	BOOST_CHECK_EQUAL(examine({picture_only, complete}), some_sound);
	BOOST_CHECK_EQUAL(examine({complete, picture_only}), some_sound);

	/* A DCP with only text can be examined, but not played or used to make another DCP */
	auto text = make_shared<dcp::SMPTETextAsset>();
	text->write(dir / "text.mxf");
	auto text_only = make_shared<dcp::Reel>();
	text_only->add(make_shared<dcp::ReelSMPTETextAsset>(dcp::TextType::OPEN_SUBTITLE, text, dcp::Fraction(24, 1), 24, 0));
	BOOST_CHECK_EQUAL(examine({text_only, complete}), no_picture);
	BOOST_CHECK_EQUAL(examine({text_only}), "");
	auto text_dcp = make_shared<DCPContent>(dir);
	auto text_film = new_test_film("dcp_examiner_incomplete_reels_test_text", { text_dcp, content_factory("test/data/flat_red.png")[0] });
	Player player(text_film, Image::Alignment::COMPACT, false);
	player.seek(dcpomatic::DCPTime(), true);
	while (!player.pass()) {}
	BOOST_CHECK_EXCEPTION(
		make_dcp(text_film, TranscodeJob::ChangedBehaviour::IGNORE),
		std::runtime_error,
		[](std::runtime_error const& e) { return string(e.what()) == "Some of your content is a DCP with no picture"; }
		);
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
	auto sound_only = make_shared<dcp::Reel>();
	sound_only->add(reel->main_sound());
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
		add_cpl({sound_only, reel}),
		add_cpl({reel, picture_only}),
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
