/*
    Copyright (C) 2019-2021 Carl Hetherington <cth@carlh.net>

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


/** @file  test/dcp_decoder_test.cc
 *  @brief Test DCPDecoder class.
 *  @ingroup selfcontained
 */


#include "lib/atmos_decoder.h"
#include "lib/audio_content.h"
#include "lib/butler.h"
#include "lib/config.h"
#include "lib/content_factory.h"
#include "lib/dcp_content.h"
#include "lib/dcp_decoder.h"
#include "lib/examine_content_job.h"
#include "lib/film.h"
#include "lib/image_proxy.h"
#include "lib/job_manager.h"
#include "lib/piece.h"
#include "lib/player.h"
#include "lib/referenced_reel_asset.h"
#include "lib/video_content.h"
#include "lib/video_decoder.h"
#include "test.h"
#include <dcp/atmos_asset.h>
#include <dcp/cpl.h>
#include <dcp/dcp.h>
#include <dcp/reel.h>
#include <dcp/reel_atmos_asset.h>
#include <dcp/reel_picture_asset.h>
#include <dcp/reel_sound_asset.h>
#include <boost/test/unit_test.hpp>
#include <iostream>


using std::function;
using std::list;
using std::make_shared;
using std::shared_ptr;
using std::string;
using std::vector;
using namespace dcpomatic;


/* Check that DCPDecoder reuses old data when it should */
BOOST_AUTO_TEST_CASE (check_reuse_old_data_test)
{
	/* Make some DCPs */

	auto ov = new_test_film("check_reuse_old_data_ov", content_factory("test/data/flat_red.png"));
	make_and_verify_dcp (ov);

	auto ov_content = make_shared<DCPContent>(ov->dir(ov->dcp_name(false)));
	auto vf = new_test_film("check_reuse_old_data_vf", {ov_content, content_factory("test/data/L.wav")[0]});
	ov_content->set_reference_video (true);
	make_and_verify_dcp(vf, {dcp::VerificationNote::Code::EXTERNAL_ASSET}, false);

	auto encrypted = new_test_film("check_reuse_old_data_decrypted");
	encrypted->examine_and_add_content(content_factory("test/data/flat_red.png"));
	BOOST_REQUIRE (!wait_for_jobs());
	encrypted->set_encrypt_picture(true);
	encrypted->set_encrypt_sound(true);
	encrypted->set_encrypt_text(true);
	make_and_verify_dcp (encrypted);

	dcp::DCP encrypted_dcp (encrypted->dir(encrypted->dcp_name()));
	encrypted_dcp.read ();

	auto signer = Config::instance()->signer_chain();
	BOOST_REQUIRE(signer->valid());

	auto const decrypted_kdm = encrypted->make_kdm(encrypted_dcp.cpls().front()->file().get(), dcp::LocalTime ("2030-07-21T00:00:00+00:00"), dcp::LocalTime ("2031-07-21T00:00:00+00:00"));
	auto const kdm = decrypted_kdm.encrypt(signer, Config::instance()->decryption_chain()->leaf(), {}, dcp::Formulation::MODIFIED_TRANSITIONAL_1, true, 0);

	/* Add just the OV to a new project, move it around a bit and check that
	   the _reels get reused.
	*/
	auto test = new_test_film("check_reuse_old_data_test1");
	ov_content = make_shared<DCPContent>(ov->dir(ov->dcp_name(false)));
	test->examine_and_add_content({ov_content});
	BOOST_REQUIRE (!wait_for_jobs());
	auto player = make_shared<Player>(test, Image::Alignment::COMPACT, false);

	auto decoder = std::dynamic_pointer_cast<DCPDecoder>(player->_pieces.front()->decoder);
	BOOST_REQUIRE (decoder);
	auto reels = decoder->reels();

	ov_content->set_position (test, dcpomatic::DCPTime(96000));
	decoder = std::dynamic_pointer_cast<DCPDecoder>(player->_pieces.front()->decoder);
	BOOST_REQUIRE (decoder);
	BOOST_REQUIRE (reels == decoder->reels());

	/* Add the VF to a new project, then add the OV and check that the
	   _reels did not get reused.
	*/
	test = new_test_film("check_reuse_old_data_test2");
	auto vf_content = make_shared<DCPContent>(vf->dir(vf->dcp_name(false)));
	test->examine_and_add_content({vf_content});
	BOOST_REQUIRE (!wait_for_jobs());
	player = make_shared<Player>(test, Image::Alignment::COMPACT, false);

	decoder = std::dynamic_pointer_cast<DCPDecoder>(player->_pieces.front()->decoder);
	BOOST_REQUIRE (decoder);
	reels = decoder->reels();

	vf_content->add_ov (ov->dir(ov->dcp_name(false)));
	JobManager::instance()->add(make_shared<ExamineContentJob>(vector<shared_ptr<Content>>{vf_content}, false));
	BOOST_REQUIRE (!wait_for_jobs());
	decoder = std::dynamic_pointer_cast<DCPDecoder>(player->_pieces.front()->decoder);
	BOOST_REQUIRE (decoder);
	BOOST_REQUIRE (reels != decoder->reels());

	/* Add a KDM to an encrypted DCP and check that the _reels did not get reused */
	test = new_test_film("check_reuse_old_data_test3");
	auto encrypted_content = make_shared<DCPContent>(encrypted->dir(encrypted->dcp_name(false)));
	test->examine_and_add_content({encrypted_content});
	BOOST_REQUIRE (!wait_for_jobs());
	player = make_shared<Player>(test, Image::Alignment::COMPACT, false);

	decoder = std::dynamic_pointer_cast<DCPDecoder>(player->_pieces.front()->decoder);
	BOOST_REQUIRE (decoder);
	reels = decoder->reels();

	encrypted_content->add_kdm (kdm);
	JobManager::instance()->add(make_shared<ExamineContentJob>(vector<shared_ptr<Content>>{encrypted_content}, false));
	BOOST_REQUIRE (!wait_for_jobs());
	decoder = std::dynamic_pointer_cast<DCPDecoder>(player->_pieces.front()->decoder);
	BOOST_REQUIRE (decoder);
	BOOST_REQUIRE (reels != decoder->reels());
}


/** Make a DCP with one reel of picture and sound, then replace its CPL with one that has other reels.
 *  @param seconds Length of the picture and sound.
 *  @param make_reels Function which is given the DCP's directory and its reel, and returns the reels of the new CPL.
 *  @return Directory of the DCP.
 */
static
boost::filesystem::path
make_dcp_with_reels(
	string name,
	int seconds,
	bool three_d,
	function<vector<shared_ptr<dcp::Reel>> (boost::filesystem::path, shared_ptr<dcp::Reel>)> make_reels
	)
{
	auto picture = content_factory("test/data/flat_red.png")[0];
	auto film = new_test_film(name, { picture });
	film->set_three_d(three_d);
	picture->video->set_length(seconds * 24);
	make_and_verify_dcp(film);

	auto const dir = film->dir(film->dcp_name());
	dcp::DCP picture_dcp(dir);
	picture_dcp.read();
	BOOST_REQUIRE_EQUAL(picture_dcp.cpls().size(), 1U);
	BOOST_REQUIRE_EQUAL(picture_dcp.cpls()[0]->reels().size(), 1U);

	auto cpl = make_shared<dcp::CPL>("Reels", dcp::ContentKind::TEST, dcp::Standard::SMPTE);
	for (auto reel: make_reels(dir, picture_dcp.cpls()[0]->reels()[0])) {
		cpl->add(reel);
	}
	dcp::DCP dcp(dir);
	dcp.add(cpl);
	dcp.write_xml();

	return dir;
}


/** Make a DCP with a 10s reel that has only Atmos, then a 20s reel of picture and sound.
 *  @return Directory of the DCP.
 */
static
boost::filesystem::path
make_dcp_with_atmos_only_reel(string name)
{
	return make_dcp_with_reels(name, 20, false, [](boost::filesystem::path dir, shared_ptr<dcp::Reel> reel) {
		boost::filesystem::copy_file("test/data/atmos_0.mxf", dir / "atmos.mxf");
		auto atmos_reel = make_shared<dcp::Reel>();
		atmos_reel->add(make_shared<dcp::ReelAtmosAsset>(make_shared<dcp::AtmosAsset>(dir / "atmos.mxf"), 0));
		return vector<shared_ptr<dcp::Reel>>{atmos_reel, reel};
	});
}


/** Play the first 35 seconds of a DCP and check that all its video and audio arrives in order */
static
void
check_playback(string name, boost::filesystem::path dir)
{
	auto film = new_test_film(name, { make_shared<DCPContent>(dir) });

	Player player(film, Image::Alignment::COMPACT, false);
	Butler butler(
		film,
		player,
		AudioMapping(6, 6),
		6,
		AV_PIX_FMT_RGB24,
		VideoRange::FULL,
		Image::Alignment::PADDED,
		true,
		false,
		Butler::Video::ENABLED,
		Butler::Audio::ENABLED
		);

	int const audio_frames = 48000 / 24;
	vector<float> audio(audio_frames * 6);
	for (int i = 0; i < 35 * 24; ++i) {
		auto const time = DCPTime::from_frames(i, 24);
		auto const video_time = butler.get_video(Butler::Behaviour::BLOCKING).second;
		butler.rethrow();
		BOOST_REQUIRE(video_time == time);
		auto const audio_time = butler.get_audio(Butler::Behaviour::BLOCKING, audio.data(), audio_frames);
		butler.rethrow();
		BOOST_REQUIRE(audio_time);
		BOOST_REQUIRE(*audio_time == time);
	}
}


/** Decode and seek in a DCP whose first reel has no picture, only Atmos */
BOOST_AUTO_TEST_CASE(dcp_decoder_reel_without_picture_test)
{
	auto content = make_shared<DCPContent>(make_dcp_with_atmos_only_reel("dcp_decoder_reel_without_picture_test_dcp"));
	auto film = new_test_film("dcp_decoder_reel_without_picture_test", { content });

	DCPDecoder decoder(film, content, false, false, shared_ptr<DCPDecoder>());
	vector<Frame> atmos;
	decoder.atmos->Data.connect([&atmos](ContentAtmos data) { atmos.push_back(data.frame); });
	vector<ContentTime> video;
	decoder.video->Data.connect([&video](ContentVideo data) { video.push_back(data.time); });

	auto check = [&](Frame first_atmos, size_t atmos_frames, ContentTime first_video, size_t video_frames) {
		while (!decoder.pass()) {}
		BOOST_CHECK_EQUAL(atmos.size(), atmos_frames);
		if (!atmos.empty()) {
			BOOST_CHECK_EQUAL(atmos.front(), first_atmos);
		}
		BOOST_REQUIRE_EQUAL(video.size(), video_frames);
		BOOST_CHECK(video.front() == first_video);
		atmos.clear();
		video.clear();
	};

	/* The reel with no picture gives black */
	check(0, 240, ContentTime(), 720);
	/* Inside the reel with no picture */
	decoder.seek(ContentTime::from_seconds(5), true);
	check(120, 120, ContentTime::from_seconds(5), 600);
	/* Past it */
	decoder.seek(ContentTime::from_seconds(15), true);
	check(0, 0, ContentTime::from_seconds(15), 360);
}


/** Check that a reel with no picture in a 3D DCP gives black for both eyes */
BOOST_AUTO_TEST_CASE(dcp_decoder_3d_reel_without_picture_test)
{
	auto dir = make_dcp_with_reels("dcp_decoder_3d_reel_without_picture_test_dcp", 2, true, [](boost::filesystem::path, shared_ptr<dcp::Reel> reel) {
		auto sound_reel = make_shared<dcp::Reel>();
		sound_reel->add(reel->main_sound());
		return vector<shared_ptr<dcp::Reel>>{reel, sound_reel, reel};
	});
	auto content = make_shared<DCPContent>(dir);
	auto film = new_test_film("dcp_decoder_3d_reel_without_picture_test", { content });
	BOOST_REQUIRE(content->video->frame_type() == VideoFrameType::THREE_D);

	DCPDecoder decoder(film, content, false, false, shared_ptr<DCPDecoder>());
	int frames = 0;
	decoder.video->Data.connect([&frames](ContentVideo data) {
		BOOST_CHECK(data.time == ContentTime::from_frames(frames / 2, 24));
		BOOST_CHECK(data.eyes == ((frames % 2) ? Eyes::RIGHT : Eyes::LEFT));
		if (frames >= 48 * 2 && frames < 2 * 48 * 2) {
			/* The black must be XYZ like the DCP's pictures, or any text burnt into it will have the wrong colours */
			BOOST_CHECK(data.image->image(Image::Alignment::PADDED).image->pixel_format() == AV_PIX_FMT_XYZ12LE);
		}
		++frames;
	});
	while (!decoder.pass()) {}
	BOOST_CHECK_EQUAL(frames, 3 * 48 * 2);
}


/** Play a DCP whose first reel is long and has sound but no picture */
BOOST_AUTO_TEST_CASE(play_long_reel_without_picture_test)
{
	auto dir = make_dcp_with_reels("play_long_reel_without_picture_test_dcp", 30, false, [](boost::filesystem::path, shared_ptr<dcp::Reel> reel) {
		auto sound_reel = make_shared<dcp::Reel>();
		sound_reel->add(reel->main_sound());
		return vector<shared_ptr<dcp::Reel>>{sound_reel, reel, reel};
	});
	check_playback("play_long_reel_without_picture_test", dir);
}


/** Play a DCP whose first reel is long and has picture but no sound */
BOOST_AUTO_TEST_CASE(play_long_reel_without_sound_test)
{
	auto dir = make_dcp_with_reels("play_long_reel_without_sound_test_dcp", 30, false, [](boost::filesystem::path, shared_ptr<dcp::Reel> reel) {
		auto picture_reel = make_shared<dcp::Reel>();
		picture_reel->add(reel->main_picture());
		return vector<shared_ptr<dcp::Reel>>{picture_reel, reel};
	});
	check_playback("play_long_reel_without_sound_test", dir);
}


/** Refer to a DCP whose first reel has no picture or sound, only Atmos */
BOOST_AUTO_TEST_CASE(reference_reel_without_picture_test)
{
	auto content = make_shared<DCPContent>(make_dcp_with_atmos_only_reel("reference_reel_without_picture_test_dcp"));
	auto film = new_test_film("reference_reel_without_picture_test", { content });
	film->set_reel_type(ReelType::BY_VIDEO_CONTENT);
	film->set_audio_channels(content->audio->stream()->channels());
	content->set_reference_video(true);
	content->set_reference_audio(true);

	auto const assets = get_referenced_reel_assets(film, film->playlist());
	BOOST_REQUIRE_EQUAL(assets.size(), 2U);
	for (auto const& asset: assets) {
		BOOST_CHECK(asset.period.from == DCPTime::from_seconds(10));
	}
}
