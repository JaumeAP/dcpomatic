/*
    Copyright (C) 2026 Jaume AP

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


#include "lib/decklink_frame.h"
#include "lib/decklink_queue.h"
#include "lib/util.h"
#include "lib/content_factory.h"
#include "lib/film.h"
#include "lib/player.h"
#include "lib/player_video.h"
#include "lib/text_content.h"
#include "lib/raw_image_proxy.h"
#include <dcp/colour_conversion.h>
#include "lib/colour_conversion.h"
#include "test.h"
#include <atomic>
#include <chrono>
#include <thread>
#include "lib/image.h"
#include <boost/test/unit_test.hpp>


using std::vector;


/* Mode ids and frame rates as the DeckLink SDK 12.0's DeckLinkAPIModes.h gives them */
static vector<DeckLinkMode> const modes = {
	{ 0x48703234, { 1920, 1080 }, 1000, 24000 },   /* bmdModeHD1080p24 */
	{ 0x32643233, { 2048, 1080 }, 1001, 24000 },   /* bmdMode2kDCI2398 */
	{ 0x32643234, { 2048, 1080 }, 1000, 24000 },   /* bmdMode2kDCI24 */
	{ 0x32643235, { 2048, 1080 }, 1000, 25000 },   /* bmdMode2kDCI25 */
	{ 0x34643234, { 4096, 2160 }, 1000, 24000 },   /* bmdMode4kDCI24 */
};


BOOST_AUTO_TEST_CASE(choose_decklink_mode_test)
{
	BOOST_CHECK_EQUAL(choose_decklink_mode(modes, { 1998, 1080 }, 24)->id, 0x32643234U);
	BOOST_CHECK_EQUAL(choose_decklink_mode(modes, { 2048, 858 }, 24)->id, 0x32643234U);
	BOOST_CHECK_EQUAL(choose_decklink_mode(modes, { 1998, 1080 }, 25)->id, 0x32643235U);
	BOOST_CHECK_EQUAL(choose_decklink_mode(modes, { 3996, 2160 }, 24)->id, 0x34643234U);
	BOOST_CHECK_EQUAL(choose_decklink_mode(modes, { 1920, 1080 }, 24)->id, 0x48703234U);
	BOOST_CHECK(!choose_decklink_mode(modes, { 1998, 1080 }, 48));
	BOOST_CHECK(!choose_decklink_mode(modes, { 4096, 2160 }, 25));
}


BOOST_AUTO_TEST_CASE(r210_row_bytes_test)
{
	/* From the DeckLink SDK manual's 'r210' row formula: ((width + 63) / 64) * 256 */
	BOOST_CHECK_EQUAL(r210_row_bytes(2048), 8192);
	BOOST_CHECK_EQUAL(r210_row_bytes(1998), 8192);
	BOOST_CHECK_EQUAL(r210_row_bytes(65), 512);
}


BOOST_AUTO_TEST_CASE(pack_r210_test)
{
	/* Two pixels, white and (half, black, white), centred in a 4x3 frame */
	Image image(AV_PIX_FMT_RGB48LE, { 2, 1 }, Image::Alignment::PADDED);
	uint16_t const pixels[6] = { 65535, 65535, 65535, 32768, 0, 65535 };
	for (int i = 0; i < 6; ++i) {
		image.data()[0][i * 2] = pixels[i] & 0xff;
		image.data()[0][i * 2 + 1] = pixels[i] >> 8;
	}

	int const row_bytes = r210_row_bytes(4);
	vector<uint8_t> out(row_bytes * 3, 0xaa);
	pack_r210(image, { 4, 3 }, out.data(), row_bytes);

	auto word = [&](int x, int y) {
		auto p = out.data() + y * row_bytes + x * 4;
		return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
	};

	/* Video levels: 0 is 64, 65535 is 940, 32768 is 64 + 438 = 502; R in bits 29-20, G in 19-10, B in 9-0 */
	uint32_t const black = (64U << 20) | (64U << 10) | 64U;
	uint32_t const white = (940U << 20) | (940U << 10) | 940U;
	uint32_t const mixed = (502U << 20) | (64U << 10) | 940U;
	BOOST_CHECK_EQUAL(black, 0x04010040U);
	BOOST_CHECK_EQUAL(white, 0x3ACEB3ACU);

	for (int x = 0; x < 4; ++x) {
		BOOST_CHECK_EQUAL(word(x, 0), black);
		BOOST_CHECK_EQUAL(word(x, 2), black);
	}
	BOOST_CHECK_EQUAL(word(0, 1), black);
	BOOST_CHECK_EQUAL(word(1, 1), white);
	BOOST_CHECK_EQUAL(word(2, 1), mixed);
	BOOST_CHECK_EQUAL(word(3, 1), black);
}


BOOST_AUTO_TEST_CASE(v210_row_bytes_test)
{
	/* From the DeckLink SDK manual's 'v210' row formula: ((width + 47) / 48) * 128 */
	BOOST_CHECK_EQUAL(v210_row_bytes(2048), 5504);
	BOOST_CHECK_EQUAL(v210_row_bytes(4096), 11008);
	BOOST_CHECK_EQUAL(v210_row_bytes(6), 128);
}


BOOST_AUTO_TEST_CASE(pack_v210_test)
{
	/* Red, red over white, black; centred in a 6x2 frame */
	Image image(AV_PIX_FMT_RGB48LE, { 2, 2 }, Image::Alignment::PADDED);
	uint16_t const rows[2][6] = { { 65535, 0, 0, 65535, 0, 0 }, { 65535, 65535, 65535, 0, 0, 0 } };
	for (int y = 0; y < 2; ++y) {
		auto p = image.data()[0] + y * image.stride()[0];
		for (int i = 0; i < 6; ++i) {
			p[i * 2] = rows[y][i] & 0xff;
			p[i * 2 + 1] = rows[y][i] >> 8;
		}
	}

	int const row_bytes = v210_row_bytes(6);
	vector<uint8_t> out(row_bytes * 2, 0xaa);
	pack_v210(image, { 6, 2 }, out.data(), row_bytes);

	auto word = [&](int y, int i) {
		auto p = out.data() + y * row_bytes + i * 4;
		return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
	};
	auto pack = [](uint32_t a, uint32_t b, uint32_t c) {
		return a | (b << 10) | (c << 20);
	};

	/* Rec. 709 10-bit video levels: black is Y'CbCr 64, 512, 512, white 940, 512, 512 and red 250, 409, 960
	 * (Rec. ITU-R BT.709-6 table 4.6 with 10-bit quantisation).  Words hold Cb0 Y0 Cr0, Y1 Cb2 Y2, Cr2 Y3 Cb4,
	 * Y4 Cr4 Y5, each from bit 0; chroma is shared by each pair of pixels.
	 */
	BOOST_CHECK_EQUAL(word(0, 0), pack(512, 64, 512));
	BOOST_CHECK_EQUAL(word(0, 1), pack(64, 409, 250));
	BOOST_CHECK_EQUAL(word(0, 2), pack(960, 250, 512));
	BOOST_CHECK_EQUAL(word(0, 3), pack(64, 512, 64));

	BOOST_CHECK_EQUAL(word(1, 0), pack(512, 64, 512));
	BOOST_CHECK_EQUAL(word(1, 1), pack(64, 512, 940));
	BOOST_CHECK_EQUAL(word(1, 2), pack(512, 64, 512));
	BOOST_CHECK_EQUAL(word(1, 3), pack(64, 512, 64));

	/* Red filling the frame's first pair of pixels: the first word holds its Cb, Y and Cr */
	Image red(AV_PIX_FMT_RGB48LE, { 6, 1 }, Image::Alignment::PADDED);
	for (int x = 0; x < 6; ++x) {
		auto p = red.data()[0] + x * 6;
		p[0] = p[1] = 0xff;
		p[2] = p[3] = p[4] = p[5] = 0;
	}
	vector<uint8_t> red_out(row_bytes, 0xaa);
	pack_v210(red, { 6, 1 }, red_out.data(), row_bytes);
	auto red_word = [&](int i) {
		auto p = red_out.data() + i * 4;
		return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
	};
	BOOST_CHECK_EQUAL(red_word(0), pack(409, 250, 960));
	BOOST_CHECK_EQUAL(red_word(1), pack(250, 409, 250));
	BOOST_CHECK_EQUAL(red_word(2), pack(960, 250, 409));
	BOOST_CHECK_EQUAL(red_word(3), pack(250, 960, 250));

	/* The rest of each row is black */
	for (int y = 0; y < 2; ++y) {
		for (int i = 4; i < row_bytes / 4; i += 4) {
			BOOST_CHECK_EQUAL(word(y, i), pack(512, 64, 512));
			BOOST_CHECK_EQUAL(word(y, i + 1), pack(64, 512, 64));
			BOOST_CHECK_EQUAL(word(y, i + 2), pack(512, 64, 512));
			BOOST_CHECK_EQUAL(word(y, i + 3), pack(64, 512, 64));
		}
	}
}


BOOST_AUTO_TEST_CASE(r12l_row_bytes_test)
{
	/* 'R12L' packs 8 pixels in 36 bytes */
	BOOST_CHECK_EQUAL(r12l_row_bytes(2048), 9216);
	BOOST_CHECK_EQUAL(r12l_row_bytes(4096), 18432);
	BOOST_CHECK_EQUAL(r12l_row_bytes(8), 36);
	BOOST_CHECK_EQUAL(r12l_row_bytes(9), 72);
}


BOOST_AUTO_TEST_CASE(pack_r12l_test)
{
	/* Four pixels centred in an 8x3 frame, so at x = 2 to 5 of the middle row */
	Image image(AV_PIX_FMT_RGB48LE, { 4, 1 }, Image::Alignment::PADDED);
	uint16_t const pixels[12] = {
		0x1230, 0x4560, 0x7890,
		65535, 65535, 65535,
		0, 0, 0,
		65535, 0, 32768
	};
	for (int i = 0; i < 12; ++i) {
		image.data()[0][i * 2] = pixels[i] & 0xff;
		image.data()[0][i * 2 + 1] = pixels[i] >> 8;
	}

	int const row_bytes = r12l_row_bytes(8);
	vector<uint8_t> out(row_bytes * 3, 0xaa);
	pack_r12l(image, { 8, 3 }, out.data(), row_bytes);

	/* Full range: 0x1230 is 0x123, 65535 is 0xfff, 32768 is 0x800. R, G, B of each pixel are 12-bit components one
	 * after another in a bitstream that fills each byte from its lowest bit, so pixel 2 starts at bit 72 (byte 9),
	 * pixel 3 at bit 108 (the high half of byte 13) and pixel 5 at bit 180 (the high half of byte 22).
	 */
	vector<uint8_t> expected(row_bytes, 0);
	expected[9] = 0x23;
	expected[10] = 0x61;
	expected[11] = 0x45;
	expected[12] = 0x89;
	expected[13] = 0xf7;
	expected[14] = expected[15] = expected[16] = expected[17] = 0xff;
	expected[22] = 0xf0;
	expected[23] = 0xff;
	expected[26] = 0x80;

	for (int i = 0; i < row_bytes; ++i) {
		BOOST_TEST_INFO("byte " << i);
		BOOST_CHECK_EQUAL(int(out[i]), 0);
		BOOST_TEST_INFO("byte " << i);
		BOOST_CHECK_EQUAL(int(out[row_bytes + i]), int(expected[i]));
		BOOST_TEST_INFO("byte " << i);
		BOOST_CHECK_EQUAL(int(out[row_bytes * 2 + i]), 0);
	}
}


/** A copy of a frame for another size has its text scaled with it */
BOOST_AUTO_TEST_CASE(player_video_copy_for_size_test)
{
	auto picture = content_factory("test/data/flat_red.png")[0];
	auto subtitles = content_factory("test/data/subrip2.srt")[0];
	auto film = new_test_film("player_video_copy_for_size_test", { picture, subtitles });
	subtitles->only_text()->set_use(true);
	subtitles->only_text()->set_burn(true);

	Player player(film, Image::Alignment::COMPACT, false);
	player.set_always_burn_open_subtitles();
	player.set_video_container_size(dcp::Size(999, 540));

	std::shared_ptr<PlayerVideo> small;
	player.Video.connect([&small](std::shared_ptr<PlayerVideo> video, dcpomatic::DCPTime) {
		if (!small && video->text()) {
			small = video;
		}
	});
	while (!small && !player.pass()) {}
	BOOST_REQUIRE(small);

	auto full = small->copy_for_size(film, film->frame_size());
	BOOST_REQUIRE(full);
	BOOST_CHECK(full->out_size() == film->frame_size());
	BOOST_REQUIRE(full->text());
	auto const factor = static_cast<double>(film->frame_size().width) / 999;
	BOOST_CHECK_EQUAL(full->text()->position.x, std::lrint(small->text()->position.x * factor));
	BOOST_CHECK_EQUAL(full->text()->image->size().width, std::lrint(small->text()->image->size().width * factor));
	BOOST_CHECK(full->image(force(AV_PIX_FMT_RGB48LE), VideoRange::FULL, false)->size() == film->frame_size());
}


/** Frames are made in other threads and given once each, in time order, until asked for again */
BOOST_AUTO_TEST_CASE(decklink_queue_test)
{
	using dcpomatic::DCPTime;

	std::atomic<int> made(0);
	DeckLinkQueue queue(4, [](std::shared_ptr<const PlayerVideo>) { return DeckLinkQueue::Picture(); }, [&made]() { ++made; });

	auto wait_for = [&made](int n) {
		for (int i = 0; i < 1000 && made < n; ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		BOOST_REQUIRE_EQUAL(made.load(), n);
	};

	for (int i: { 3, 1, 2 }) {
		queue.put(DCPTime::from_seconds(i), {});
	}
	wait_for(3);

	auto ready = queue.take_ready(DCPTime::from_seconds(2));
	BOOST_REQUIRE_EQUAL(ready.size(), 2U);
	BOOST_CHECK(ready[0].first == DCPTime::from_seconds(2));
	BOOST_CHECK(ready[1].first == DCPTime::from_seconds(3));
	BOOST_CHECK(queue.take_ready(DCPTime::from_seconds(2)).empty());

	queue.give_again();
	BOOST_CHECK_EQUAL(queue.take_ready(DCPTime()).size(), 3U);

	queue.prune(DCPTime::from_seconds(3));
	queue.give_again();
	BOOST_CHECK_EQUAL(queue.take_ready(DCPTime()).size(), 1U);

	queue.clear();
	queue.give_again();
	BOOST_CHECK(queue.take_ready(DCPTime()).empty());

	int const many = DeckLinkQueue::MAXIMUM_FRAMES + 20;
	for (int i = 0; i < many; ++i) {
		queue.put(DCPTime::from_seconds(i), {});
	}
	for (int i = 0; i < 1000 && queue.take_ready(DCPTime::from_seconds(many - 1)).empty(); ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	queue.give_again();
	auto const kept = queue.take_ready(DCPTime());
	BOOST_REQUIRE_EQUAL(kept.size(), static_cast<size_t>(DeckLinkQueue::MAXIMUM_FRAMES));
	BOOST_CHECK(kept.front().first == DCPTime::from_seconds(20));
}


/** The timecode is written in white on black near the bottom of the picture, and nowhere else */
BOOST_AUTO_TEST_CASE(burn_timecode_test)
{
	Image image(AV_PIX_FMT_RGB48LE, dcp::Size(1998, 1080), Image::Alignment::COMPACT);
	image.make_black();
	for (int i = 0; i < image.stride()[0] * 1080 / 2; ++i) {
		reinterpret_cast<uint16_t*>(image.data()[0])[i] = 0x1000;
	}

	burn_timecode(image, dcpomatic::HMSF(1, 0, 0, 0));

	auto value = [&image](int x, int y) {
		return reinterpret_cast<uint16_t const*>(image.data()[0] + y * image.stride()[0])[x * 3];
	};

	/* A dot is 1998 / 160 = 12 pixels; the box is 45 dots by 7, centred, 54 lines above the bottom */
	int const left = (1998 - 45 * 12) / 2;
	int const top = 1080 - 7 * 12 - 54;
	BOOST_CHECK_EQUAL(value(0, 0), 0x1000);
	BOOST_CHECK_EQUAL(value(left - 1, top), 0x1000);
	BOOST_CHECK_EQUAL(value(left, top - 1), 0x1000);
	/* Border */
	BOOST_CHECK_EQUAL(value(left, top), 0);
	/* Top left dot of the first 0 */
	BOOST_CHECK_EQUAL(value(left + 12, top + 12), 0xffff);
	/* Its middle is empty */
	BOOST_CHECK_EQUAL(value(left + 24, top + 24), 0);
}


/** A frame with no content is black; a Rec. 2020 frame comes out as RGB48LE, converted to Rec. 709 */
BOOST_AUTO_TEST_CASE(decklink_image_test)
{
	BOOST_CHECK(!decklink_image({}));

	auto source = std::make_shared<Image>(AV_PIX_FMT_RGB24, dcp::Size(640, 360), Image::Alignment::PADDED);
	for (int y = 0; y < 360; ++y) {
		auto p = source->data()[0] + y * source->stride()[0];
		for (int x = 0; x < 640; ++x) {
			*p++ = 0;
			*p++ = 192;
			*p++ = 0;
		}
	}

	auto video = [source](boost::optional<ColourConversion> conversion) {
		return std::make_shared<PlayerVideo>(
			std::make_shared<RawImageProxy>(source),
			Crop(), boost::optional<double>(), dcp::Size(640, 360), dcp::Size(640, 360), Eyes::BOTH, Part::WHOLE,
			conversion, VideoRange::FULL, std::weak_ptr<Content>(), boost::optional<dcpomatic::ContentTime>(), false
			);
	};

	auto plain = decklink_image(video({}));
	auto converted = decklink_image(video(ColourConversion(dcp::ColourConversion::rec2020_to_xyz())));
	BOOST_REQUIRE(plain);
	BOOST_REQUIRE(converted);
	BOOST_CHECK_EQUAL(converted->pixel_format(), AV_PIX_FMT_RGB48LE);
	BOOST_CHECK(converted->size() == dcp::Size(640, 360));

	/* The conversion is the preview's; pure Rec. 2020 green is outside Rec. 709, so red and blue clip to nothing */
	auto pixel = [](std::shared_ptr<const Image> image, int component) {
		return reinterpret_cast<uint16_t const*>(image->data()[0] + 180 * image->stride()[0])[320 * 3 + component];
	};
	BOOST_CHECK(pixel(converted, 1) != pixel(plain, 1));
	BOOST_CHECK_EQUAL(pixel(converted, 0), 0);
	BOOST_CHECK_EQUAL(pixel(converted, 2), 0);
}
