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


#include "lib/colour_conversion.h"
#include "lib/decklink_image.h"
#include "lib/decklink_queue.h"
#include "lib/image.h"
#include "lib/player_video.h"
#include "lib/raw_image_proxy.h"
#include <dcp/colour_conversion.h>
#include <boost/test/unit_test.hpp>
#include <atomic>
#include <chrono>
#include <thread>


using std::shared_ptr;
using dcpomatic::DCPTime;


static void
wait_for(std::atomic<int> const& count, int n)
{
	for (int i = 0; i < 1000 && count < n; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	BOOST_REQUIRE_EQUAL(count.load(), n);
}


/** Only the frames in the window are made, and each is given once until asked for again */
BOOST_AUTO_TEST_CASE(decklink_queue_test)
{
	std::atomic<int> made(0);
	DeckLinkQueue queue(
		4,
		[](shared_ptr<const PlayerVideo>, shared_ptr<const PlayerVideo>) { return DeckLinkQueue::Picture(); },
		[&made]() { ++made; }
		);

	for (int i = 0; i < 8; ++i) {
		queue.put(DCPTime::from_seconds(i), {});
	}
	wait_for(made, DeckLinkQueue::PAUSED_FRAMES);
	BOOST_CHECK(queue.picture(DCPTime()));
	BOOST_CHECK(!queue.picture(DCPTime::from_seconds(DeckLinkQueue::PAUSED_FRAMES)));

	queue.set_window(DCPTime::from_seconds(2), 96, false);
	wait_for(made, 8);
	BOOST_CHECK(!queue.picture(DCPTime::from_seconds(1)));

	auto ready = queue.take_ready(DCPTime::from_seconds(3));
	BOOST_REQUIRE_EQUAL(ready.size(), 5U);
	BOOST_CHECK(ready.front().first == DCPTime::from_seconds(3));
	BOOST_CHECK(queue.take_ready(DCPTime::from_seconds(3)).empty());

	queue.give_again();
	BOOST_CHECK_EQUAL(queue.take_ready(DCPTime()).size(), 6U);

	queue.clear();
	queue.give_again();
	BOOST_CHECK(queue.take_ready(DCPTime()).empty());

	/* The oldest frames go when there are too many */
	int const many = DeckLinkQueue::MAXIMUM_FRAMES + 20;
	queue.set_window(DCPTime(), 0, false);
	for (int i = 0; i < many; ++i) {
		queue.put(DCPTime::from_seconds(i), {});
	}
	made = 0;
	queue.set_window(DCPTime(), DeckLinkQueue::MAXIMUM_FRAMES, false);
	wait_for(made, DeckLinkQueue::MAXIMUM_FRAMES);
	auto const kept = queue.take_ready(DCPTime());
	BOOST_REQUIRE_EQUAL(kept.size(), static_cast<size_t>(DeckLinkQueue::MAXIMUM_FRAMES));
	BOOST_CHECK(kept.front().first == DCPTime::from_seconds(20));
}


/** While running, a frame which could not be made before it is due is left out */
BOOST_AUTO_TEST_CASE(decklink_queue_running_test)
{
	std::atomic<int> made(0);
	DeckLinkQueue queue(
		1,
		[](shared_ptr<const PlayerVideo>, shared_ptr<const PlayerVideo>) {
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			return DeckLinkQueue::Picture();
		},
		[&made]() { ++made; }
		);

	/* Time one frame */
	queue.put(DCPTime(), {});
	wait_for(made, 1);

	queue.set_window(DCPTime(), 0, false);
	queue.put(DCPTime::from_seconds(0.05), {});
	queue.put(DCPTime::from_seconds(1), {});
	queue.set_window(DCPTime(), 96, true);
	wait_for(made, 2);
	BOOST_CHECK(queue.picture(DCPTime::from_seconds(1)));
	BOOST_CHECK(!queue.picture(DCPTime::from_seconds(0.05)));
}


/** @return a frame of one colour */
static shared_ptr<PlayerVideo>
flat(dcp::Size size, int r, int g, int b, boost::optional<ColourConversion> conversion = boost::none)
{
	auto image = std::make_shared<Image>(AV_PIX_FMT_RGB24, size, Image::Alignment::PADDED);
	for (int y = 0; y < size.height; ++y) {
		auto p = image->data()[0] + y * image->stride()[0];
		for (int x = 0; x < size.width; ++x) {
			*p++ = r;
			*p++ = g;
			*p++ = b;
		}
	}

	return std::make_shared<PlayerVideo>(
		std::make_shared<RawImageProxy>(image),
		Crop(), boost::optional<double>(), size, size, Eyes::BOTH, Part::WHOLE,
		conversion, VideoRange::FULL, std::weak_ptr<Content>(), boost::optional<dcpomatic::ContentTime>(), false
		);
}


/** @return a component of the middle pixel of an RGB48LE image, from 0 to 255 */
static int
middle(shared_ptr<const Image> image, int component)
{
	auto const size = image->size();
	auto const row = reinterpret_cast<uint16_t const*>(image->data()[0] + size.height / 2 * image->stride()[0]);
	return (row[size.width / 2 * 3 + component] + 128) / 257;
}


BOOST_AUTO_TEST_CASE(decklink_image_test)
{
	BOOST_CHECK(!decklink_image({}));

	/* Red from the left eye, green and blue from the right */
	auto const size = dcp::Size(640, 360);
	auto anaglyph = decklink_image(flat(size, 200, 10, 20), flat(size, 30, 150, 100));
	BOOST_REQUIRE(anaglyph);
	BOOST_CHECK_SMALL(middle(anaglyph, 0) - 200, 2);
	BOOST_CHECK_SMALL(middle(anaglyph, 1) - 150, 2);
	BOOST_CHECK_SMALL(middle(anaglyph, 2) - 100, 2);

	/* Rec. 2020 (0x4d, 0x99, 0x66) converted to Rec. 709, computed from the matrices of BT.2087 and the
	 * transfer function of BT.709; the odd width is that of a 2K Academy container.
	 */
	auto converted = decklink_image(flat({1485, 1080}, 0x4d, 0x99, 0x66, ColourConversion(dcp::ColourConversion::rec2020_to_xyz())));
	BOOST_REQUIRE(converted);
	BOOST_CHECK(converted->size() == dcp::Size(1485, 1080));
	BOOST_CHECK_EQUAL(converted->pixel_format(), AV_PIX_FMT_RGB48LE);
	BOOST_CHECK_SMALL(middle(converted, 1) - 160, 3);
}
