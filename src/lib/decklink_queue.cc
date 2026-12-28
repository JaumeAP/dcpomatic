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


#include "dcpomatic_log.h"
#include "decklink_queue.h"
#include "filter.h"
#include "image.h"
#include "player_video.h"
#include "util.h"
#include "video_filter_graph.h"
#include "video_filter_graph_set.h"
#include <dcp/colour_conversion.h>
extern "C" {
#include <libavutil/pixfmt.h>
}


using std::function;
using std::make_pair;
using std::pair;
using std::shared_ptr;
using std::vector;
using dcpomatic::DCPTime;


shared_ptr<const Image>
decklink_image(shared_ptr<const PlayerVideo> video)
{
	if (!video) {
		return {};
	}

	shared_ptr<const Image> image = video->image(force(AV_PIX_FMT_RGB48LE), VideoRange::FULL, false);

	auto const conversion = video->colour_conversion();
	if (conversion && conversion->about_equal(dcp::ColourConversion::rec2020_to_xyz(), 1e-6)) {
		/* As the preview does; one graph for each thread, as they cannot be shared */
		thread_local Filter filter("convert", "convert", "", "colorspace=all=bt709:iall=bt2020");
		thread_local VideoFilterGraphSet graph({filter}, dcp::Fraction(24, 1));
		image = graph.get(image->size(), image->pixel_format())->process(image).front();
		if (image->pixel_format() != AV_PIX_FMT_RGB48LE) {
			image = Image::ensure_alignment(image, Image::Alignment::PADDED)->scale(
				image->size(), dcp::YUVToRGB::REC709, AV_PIX_FMT_RGB48LE, Image::Alignment::PADDED, false
				);
		}
		image = Image::ensure_alignment(image, Image::Alignment::COMPACT);
	}

	return image;
}


DeckLinkQueue::DeckLinkQueue(int threads, Make make, function<void ()> ready)
	: _work(dcpomatic::make_work_guard(_context))
	, _make(make)
	, _ready(ready)
{
	for (int i = 0; i < threads; ++i) {
		_threads.create_thread([this]() { _context.run(); });
	}
}


DeckLinkQueue::~DeckLinkQueue()
{
	_work.reset();
	_context.stop();
	_threads.join_all();
}


void
DeckLinkQueue::put(DCPTime time, shared_ptr<const PlayerVideo> video)
{
	uint64_t serial = 0;
	{
		boost::mutex::scoped_lock lm(_mutex);
		serial = ++_serial;
		_frames[time] = Entry{serial, {}, false, false};
		/* Do not grow for ever while the viewer is moved about without playing */
		while (_frames.size() > MAXIMUM_FRAMES) {
			auto const first = _frames.begin();
			auto const last = std::prev(_frames.end());
			_frames.erase((time - first->first) > (last->first - time) ? first : last);
		}
	}

	dcpomatic::post(_context, [this, time, serial, video]() {
		auto wanted = [this, time, serial]() {
			auto i = _frames.find(time);
			return i != _frames.end() && i->second.serial == serial;
		};

		{
			boost::mutex::scoped_lock lm(_mutex);
			if (!wanted()) {
				return;
			}
		}

		Picture picture;
		try {
			picture = _make(video);
		} catch (std::exception& e) {
			LOG_ERROR("Could not make a frame for the Blackmagic device: {}", e.what());
			return;
		}

		{
			boost::mutex::scoped_lock lm(_mutex);
			if (!wanted()) {
				return;
			}
			_frames[time].picture = picture;
			_frames[time].made = true;
		}

		_ready();
	});
}


vector<pair<DCPTime, DeckLinkQueue::Picture>>
DeckLinkQueue::take_ready(DCPTime from)
{
	boost::mutex::scoped_lock lm(_mutex);

	vector<pair<DCPTime, Picture>> ready;
	for (auto i = _frames.lower_bound(from); i != _frames.end(); ++i) {
		if (i->second.made && !i->second.given) {
			ready.push_back(make_pair(i->first, i->second.picture));
			i->second.given = true;
		}
	}

	return ready;
}


void
DeckLinkQueue::give_again()
{
	boost::mutex::scoped_lock lm(_mutex);
	for (auto& i: _frames) {
		i.second.given = false;
	}
}


void
DeckLinkQueue::prune(DCPTime before)
{
	boost::mutex::scoped_lock lm(_mutex);
	_frames.erase(_frames.begin(), _frames.lower_bound(before));
}


void
DeckLinkQueue::clear()
{
	boost::mutex::scoped_lock lm(_mutex);
	_frames.clear();
}
