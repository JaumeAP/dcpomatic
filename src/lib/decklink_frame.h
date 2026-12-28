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


/** @file  src/lib/decklink_frame.h
 *  @brief The parts of Blackmagic DeckLink output that need neither the SDK nor a device.
 */


#ifndef DCPOMATIC_DECKLINK_FRAME_H
#define DCPOMATIC_DECKLINK_FRAME_H


#include <dcp/types.h>
#include "dcpomatic_time.h"
#include <boost/optional.hpp>
#include <cstdint>
#include <vector>


class Image;


/** A display mode that a DeckLink device offers */
struct DeckLinkMode
{
	uint32_t id;
	dcp::Size size;
	/** Frame duration in units of 1 / scale seconds */
	int64_t duration;
	int64_t scale;
};


/** @return the smallest of modes that holds a frame of size and runs at exactly frame_rate frames per second, if any */
boost::optional<DeckLinkMode> choose_decklink_mode(std::vector<DeckLinkMode> const& modes, dcp::Size size, int frame_rate);

/** @return the bytes in one row of a 10-bit RGB ('r210') frame width pixels wide */
int r210_row_bytes(int width);

/** Write image, which must be AV_PIX_FMT_RGB48LE and no bigger than frame, to out as a 10-bit RGB ('r210') frame
 *  of size frame with video levels (64 to 940), centred, with black around it.
 */
void pack_r210(Image const& image, dcp::Size frame, uint8_t* out, int out_row_bytes);

/** @return the bytes in one row of a 12-bit RGB ('R12L') frame width pixels wide */
int r12l_row_bytes(int width);

/** Write image, which must be AV_PIX_FMT_RGB48LE and no bigger than frame, to out as a little-endian 12-bit RGB
 *  ('R12L') frame of size frame with full range (0 to 4095), centred, with black around it.
 */
void pack_r12l(Image const& image, dcp::Size frame, uint8_t* out, int out_row_bytes);

/** @return the bytes in one row of a 10-bit 4:2:2 Y'CbCr ('v210') frame width pixels wide */
int v210_row_bytes(int width);

/** Write image, which must be AV_PIX_FMT_RGB48LE Rec. 709 and no bigger than frame, to out as a 10-bit 4:2:2
 *  Y'CbCr ('v210') frame of size frame with Rec. 709 video levels, centred, with black around it.
 */
void pack_v210(Image const& image, dcp::Size frame, uint8_t* out, int out_row_bytes);


/** Write a timecode, in white on a black box, near the bottom of an RGB48LE image */
void burn_timecode(Image& image, dcpomatic::HMSF const& time);


#endif
