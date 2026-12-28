/*
    Copyright (C) 2026 Jaume Puig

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
#include "decklink_image.h"
#include "filter.h"
#include "image.h"
#include "player_video.h"
#include "util.h"
#include "video_filter_graph.h"
#include "video_filter_graph_set.h"
#include <dcp/colour_conversion.h>
#include <fmt/format.h>
extern "C" {
#include <libavutil/pixfmt.h>
}
#include <algorithm>
#include <map>


using std::make_pair;
using std::make_shared;
using std::shared_ptr;


/** @return image, RGB48LE Rec. 2020, converted to Rec. 709 */
static shared_ptr<const Image>
rec2020_to_rec709(shared_ptr<const Image> image)
{
	auto const size = image->size();
	/* One graph for each thread and size, as they cannot be shared */
	thread_local std::map<std::pair<int, int>, VideoFilterGraphSet> graphs;
	auto const key = make_pair(size.width, size.height);
	auto graph = graphs.find(key);
	if (graph == graphs.end()) {
		/* Say which matrices to use, or Rec. 601 is used on the way to YUV.  colorspace needs even sizes. */
		auto const chain = fmt::format(
			"scale=out_color_matrix=bt2020:out_range=tv,pad=ceil(iw/2)*2:ceil(ih/2)*2,format=yuv444p12le,"
			"colorspace=all=bt709:iall=bt2020,scale=in_color_matrix=bt709:in_range=tv,format=rgb48le,crop={}:{}:0:0",
			size.width, size.height
			);
		graph = graphs.try_emplace(key, std::vector<Filter>{Filter("convert", "convert", "", chain)}, dcp::Fraction(24, 1)).first;
	}

	auto converted = graph->second.get(size, image->pixel_format())->process(image).front();
	return Image::ensure_alignment(converted, Image::Alignment::COMPACT);
}


/** @return the RGB48LE image of one eye's frame */
static shared_ptr<const Image>
eye_image(shared_ptr<const PlayerVideo> video)
{
	shared_ptr<const Image> image = video->image(force(AV_PIX_FMT_RGB48LE), VideoRange::FULL, false);

	auto const conversion = video->colour_conversion();
	if (conversion && conversion->about_equal(dcp::ColourConversion::rec2020_to_xyz(), 1e-6)) {
		image = rec2020_to_rec709(image);
	}

	return image;
}


shared_ptr<const Image>
decklink_image(shared_ptr<const PlayerVideo> video, shared_ptr<const PlayerVideo> right_eye)
{
	if (!video) {
		return {};
	}

	auto image = eye_image(video);
	if (!right_eye) {
		return image;
	}

	auto const right = eye_image(right_eye);
	DCPOMATIC_ASSERT(right->size() == image->size());

	/* Red from the left eye, green and blue from the right */
	auto anaglyph = make_shared<Image>(*image);
	auto const size = anaglyph->size();
	for (int y = 0; y < size.height; ++y) {
		auto in = right->data()[0] + y * right->stride()[0];
		auto out = anaglyph->data()[0] + y * anaglyph->stride()[0];
		for (int x = 0; x < size.width; ++x) {
			std::copy(in + x * 6 + 2, in + x * 6 + 6, out + x * 6 + 2);
		}
	}

	return anaglyph;
}
