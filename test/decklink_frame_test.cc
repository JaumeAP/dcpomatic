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
