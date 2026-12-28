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
#include "util.h"
#include <algorithm>
#include <chrono>


using std::function;
using std::make_pair;
using std::pair;
using std::shared_ptr;
using std::vector;
using boost::optional;
using dcpomatic::DCPTime;


DeckLinkQueue::DeckLinkQueue(int threads, Make make, function<void ()> ready)
	: _make(make)
	, _ready(ready)
{
	for (int i = 0; i < threads; ++i) {
		_threads.create_thread([this]() { thread(); });
	}
}


DeckLinkQueue::~DeckLinkQueue()
{
	{
		boost::mutex::scoped_lock lm(_mutex);
		_stop = true;
		_condition.notify_all();
	}
	_threads.join_all();
}


void
DeckLinkQueue::put(DCPTime time, shared_ptr<const PlayerVideo> video, shared_ptr<const PlayerVideo> right_eye)
{
	boost::mutex::scoped_lock lm(_mutex);

	auto& entry = _frames[time];
	entry = Entry();
	entry.serial = ++_serial;
	entry.video = video;
	entry.right_eye = right_eye;

	while (_frames.size() > MAXIMUM_FRAMES) {
		_frames.erase(_frames.begin());
	}

	_condition.notify_all();
}


void
DeckLinkQueue::set_window(DCPTime from, size_t frames, bool running)
{
	boost::mutex::scoped_lock lm(_mutex);

	/* Keep a little of the past: the viewer may stop on a frame which the sound has just gone by */
	_frames.erase(_frames.begin(), _frames.lower_bound(from - DCPTime::from_seconds(0.5)));
	_from = from;
	_window = frames;
	_running = running;
	_condition.notify_all();
}


/** Must be called with _mutex held */
std::map<DCPTime, DeckLinkQueue::Entry>::iterator
DeckLinkQueue::next_to_make()
{
	/* A frame which would be ready after it should have been shown is not worth making.  Allow something
	 * for using it too, but never skip so far that we go past all that the viewer has given us.
	 */
	auto const skip = std::min(_make_time + DCPTime(_make_time.get() / 2), DCPTime::from_seconds(0.75));
	auto i = _frames.lower_bound(_running ? _from + skip : _from);
	for (size_t n = 0; i != _frames.end() && n < _window; ++i, ++n) {
		if (!i->second.making && !i->second.made) {
			return i;
		}
	}

	return _frames.end();
}


void
DeckLinkQueue::thread()
{
	start_of_thread("DeckLinkQueue");

	boost::mutex::scoped_lock lm(_mutex);
	while (!_stop) {
		auto i = next_to_make();
		if (i == _frames.end()) {
			_condition.wait(lm);
			continue;
		}

		i->second.making = true;
		auto const time = i->first;
		auto const serial = i->second.serial;
		auto video = i->second.video;
		auto right_eye = i->second.right_eye;
		lm.unlock();

		auto const start = std::chrono::steady_clock::now();
		Picture picture;
		bool failed = false;
		try {
			picture = _make(video, right_eye);
		} catch (std::exception& e) {
			LOG_ERROR("Could not make a frame for the Blackmagic device: {}", e.what());
			failed = true;
		}
		auto const taken = std::chrono::duration<double>(std::chrono::steady_clock::now() - start);
		video.reset();
		right_eye.reset();

		lm.lock();
		_make_time = DCPTime::from_seconds(taken.count());
		auto made = _frames.find(time);
		/* A failed frame is left as being made, so that it is neither tried again nor given */
		if (failed || made == _frames.end() || made->second.serial != serial) {
			continue;
		}
		made->second.video.reset();
		made->second.right_eye.reset();
		made->second.picture = picture;
		made->second.made = true;
		lm.unlock();
		_ready();
		lm.lock();
	}
}


optional<DeckLinkQueue::Picture>
DeckLinkQueue::picture(DCPTime time) const
{
	boost::mutex::scoped_lock lm(_mutex);

	auto i = _frames.find(time);
	if (i == _frames.end() || !i->second.made) {
		return {};
	}

	return i->second.picture;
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
DeckLinkQueue::clear()
{
	boost::mutex::scoped_lock lm(_mutex);
	_frames.clear();
}
