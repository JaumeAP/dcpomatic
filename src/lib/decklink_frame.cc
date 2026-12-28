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
#include <fmt/format.h>
#include <algorithm>
#include <cmath>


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


int
r12l_row_bytes(int width)
{
	return ((width + 7) / 8) * 36;
}


void
pack_r12l(Image const& image, dcp::Size frame, uint8_t* out, int out_row_bytes)
{
	DCPOMATIC_ASSERT(image.pixel_format() == AV_PIX_FMT_RGB48LE);
	auto const size = image.size();
	DCPOMATIC_ASSERT(size.width <= frame.width && size.height <= frame.height);

	int const x_offset = (frame.width - size.width) / 2;
	int const y_offset = (frame.height - size.height) / 2;

	for (int y = 0; y < frame.height; ++y) {
		auto row = out + y * out_row_bytes;
		std::fill(row, row + out_row_bytes, 0);
		int const image_y = y - y_offset;
		if (image_y < 0 || image_y >= size.height) {
			continue;
		}

		/* R, G and B of each pixel follow each other, 12 bits each, filling the bytes from their lowest bit:
		 * 8 pixels in 36 bytes.
		 */
		auto in = image.data()[0] + image_y * image.stride()[0];
		for (int x = 0; x < size.width; ++x) {
			for (int component = 0; component < 3; ++component) {
				uint32_t const v16 = in[0] | (in[1] << 8);
				uint32_t const v12 = (v16 * 4095 + 32767) / 65535;
				int const bit = ((x + x_offset) * 3 + component) * 12;
				auto p = row + bit / 8;
				if (bit % 8 == 0) {
					p[0] = v12 & 0xff;
					p[1] |= v12 >> 8;
				} else {
					p[0] |= (v12 & 0xf) << 4;
					p[1] = v12 >> 4;
				}
				in += 2;
			}
		}
	}
}


int
v210_row_bytes(int width)
{
	return ((width + 47) / 48) * 128;
}


namespace {

struct YCbCr
{
	uint32_t y;
	uint32_t cb;
	uint32_t cr;
};

}


/** @return R'G'B' from 0 to 65535 as 10-bit Rec. 709 Y'CbCr with video levels */
static YCbCr
rec709(uint16_t r, uint16_t g, uint16_t b)
{
	double const rn = r / 65535.0;
	double const gn = g / 65535.0;
	double const bn = b / 65535.0;
	double const y = 0.2126 * rn + 0.7152 * gn + 0.0722 * bn;
	return {
		static_cast<uint32_t>(std::lrint(64 + 876 * y)),
		static_cast<uint32_t>(std::lrint(512 + 448 * (bn - y) / 1.8556 * 2)),
		static_cast<uint32_t>(std::lrint(512 + 448 * (rn - y) / 1.5748 * 2))
	};
}


static void
write_little_endian(uint8_t* p, uint32_t word)
{
	p[0] = word & 0xff;
	p[1] = (word >> 8) & 0xff;
	p[2] = (word >> 16) & 0xff;
	p[3] = word >> 24;
}


void
pack_v210(Image const& image, dcp::Size frame, uint8_t* out, int out_row_bytes)
{
	DCPOMATIC_ASSERT(image.pixel_format() == AV_PIX_FMT_RGB48LE);
	auto const size = image.size();
	DCPOMATIC_ASSERT(size.width <= frame.width && size.height <= frame.height);

	int const x_offset = (frame.width - size.width) / 2;
	int const y_offset = (frame.height - size.height) / 2;
	/* Each 16 bytes of a row hold 6 pixels */
	int const groups = out_row_bytes / 16;
	YCbCr const black = { 64, 512, 512 };
	vector<YCbCr> line(groups * 6);

	for (int y = 0; y < frame.height; ++y) {
		std::fill(line.begin(), line.end(), black);
		int const image_y = y - y_offset;
		if (image_y >= 0 && image_y < size.height) {
			auto in = image.data()[0] + image_y * image.stride()[0];
			for (int x = 0; x < size.width; ++x) {
				line[x + x_offset] = rec709(in[0] | (in[1] << 8), in[2] | (in[3] << 8), in[4] | (in[5] << 8));
				in += 6;
			}
		}

		auto row = out + y * out_row_bytes;
		for (int group = 0; group < groups; ++group) {
			auto const p = line.data() + group * 6;
			/* Each pair of pixels shares the mean of their chroma */
			auto chroma = [p](int i) {
				return YCbCr{0, (p[i].cb + p[i + 1].cb + 1) / 2, (p[i].cr + p[i + 1].cr + 1) / 2};
			};
			auto const c0 = chroma(0);
			auto const c2 = chroma(2);
			auto const c4 = chroma(4);
			auto const words = row + group * 16;
			write_little_endian(words, c0.cb | (p[0].y << 10) | (c0.cr << 20));
			write_little_endian(words + 4, p[1].y | (c2.cb << 10) | (p[2].y << 20));
			write_little_endian(words + 8, c2.cr | (p[3].y << 10) | (c4.cb << 20));
			write_little_endian(words + 12, p[4].y | (c4.cr << 10) | (p[5].y << 20));
		}
	}
}


void
burn_timecode(Image& image, dcpomatic::HMSF const& time)
{
	DCPOMATIC_ASSERT(image.pixel_format() == AV_PIX_FMT_RGB48LE);

	/* The digits 0 to 9 and a colon, each 5 rows of 3 dots, the top row in the highest bits */
	static uint16_t const glyphs[] = {
		0x7b6f, 0x2c97, 0x73e7, 0x73cf, 0x5bc9, 0x79cf, 0x79ef, 0x7249, 0x7bef, 0x7bcf, 0x0410
	};

	auto const text = fmt::format("{:02}:{:02}:{:02}:{:02}", time.h, time.m, time.s, time.f);
	auto const size = image.size();
	/* The size of a dot, so that the box is a little over a quarter of the width of a 2K picture */
	auto const dot = std::max(1, size.width / 160);
	auto const width = static_cast<int>(text.length() * 4 + 1) * dot;
	auto const height = 7 * dot;
	auto const left = (size.width - width) / 2;
	auto const top = size.height - height - size.height / 20;
	if (left < 0 || top < 0) {
		return;
	}

	for (int y = 0; y < height; ++y) {
		auto row = reinterpret_cast<uint16_t*>(image.data()[0] + (top + y) * image.stride()[0]) + left * 3;
		for (int x = 0; x < width; ++x) {
			/* Which dot of which character this is, leaving a border of one dot and one between characters */
			auto const dot_x = x / dot - 1;
			auto const dot_y = y / dot - 1;
			bool lit = false;
			if (dot_x >= 0 && dot_y >= 0 && dot_y < 5 && dot_x % 4 < 3 && dot_x / 4 < static_cast<int>(text.length())) {
				auto const character = text[dot_x / 4];
				auto const glyph = glyphs[character == ':' ? 10 : character - '0'];
				lit = glyph & (1 << (14 - (dot_y * 3 + dot_x % 4)));
			}
			auto const value = lit ? 0xffff : 0;
			*row++ = value;
			*row++ = value;
			*row++ = value;
		}
	}
}
