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


#include "dcpomatic_assert.h"
#include "decklink_frame.h"
#include "image.h"


using std::vector;
using boost::optional;


optional<DeckLinkMode>
choose_decklink_mode(vector<DeckLinkMode> const& modes, dcp::Size size, int frame_rate)
{
	optional<DeckLinkMode> best;
	for (auto const& mode: modes) {
		if (mode.scale != frame_rate * mode.duration || mode.size.width < size.width || mode.size.height < size.height) {
			continue;
		}
		if (!best || mode.size.width * mode.size.height < best->size.width * best->size.height) {
			best = mode;
		}
	}
	return best;
}


int
r210_row_bytes(int width)
{
	return ((width + 63) / 64) * 256;
}


/** @return v, from 0 to 65535, as a 10-bit video level from 64 to 940 */
static uint32_t
video_level(uint16_t v)
{
	return 64 + (v * 876 + 32767) / 65535;
}


static void
write_big_endian(uint8_t* p, uint32_t word)
{
	p[0] = word >> 24;
	p[1] = (word >> 16) & 0xff;
	p[2] = (word >> 8) & 0xff;
	p[3] = word & 0xff;
}


void
pack_r210(Image const& image, dcp::Size frame, uint8_t* out, int out_row_bytes)
{
	DCPOMATIC_ASSERT(image.pixel_format() == AV_PIX_FMT_RGB48LE);
	auto const size = image.size();
	DCPOMATIC_ASSERT(size.width <= frame.width && size.height <= frame.height);

	int const x_offset = (frame.width - size.width) / 2;
	int const y_offset = (frame.height - size.height) / 2;
	uint32_t const black = (64 << 20) | (64 << 10) | 64;

	for (int y = 0; y < frame.height; ++y) {
		auto row = out + y * out_row_bytes;
		for (int x = 0; x < frame.width; ++x) {
			write_big_endian(row + x * 4, black);
		}
		int const image_y = y - y_offset;
		if (image_y < 0 || image_y >= size.height) {
			continue;
		}
		auto in = image.data()[0] + image_y * image.stride()[0];
		for (int x = 0; x < size.width; ++x) {
			auto const r = in[0] | (in[1] << 8);
			auto const g = in[2] | (in[3] << 8);
			auto const b = in[4] | (in[5] << 8);
			write_big_endian(row + (x + x_offset) * 4, (video_level(r) << 20) | (video_level(g) << 10) | video_level(b));
			in += 6;
		}
	}
}
