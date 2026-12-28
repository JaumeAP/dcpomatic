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


#ifndef DCPOMATIC_DECKLINK_QUEUE_H
#define DCPOMATIC_DECKLINK_QUEUE_H


#include "dcpomatic_time.h"
#include <boost/optional.hpp>
#include <boost/thread.hpp>
#include <boost/thread/condition.hpp>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>


class Image;
class PlayerVideo;


/** Frames which a Blackmagic device will need soon, made ready for it in several threads, since one
 *  thread cannot decode full-size frames as fast as they are shown.  Only a window of frames, starting
 *  at the time being shown, is made, as full-size images are big.
 */
class DeckLinkQueue
{
public:
	/** The most frames that we keep: more than the viewer decodes in advance */
	static constexpr size_t MAXIMUM_FRAMES = 96;
	/** The window until set_window() says otherwise, and the one to use while not playing */
	static constexpr size_t PAUSED_FRAMES = 4;

	/** A made frame */
	using Picture = std::shared_ptr<const Image>;
	/** Make a frame; the second argument is the right eye, if the two are to be combined */
	using Make = std::function<Picture (std::shared_ptr<const PlayerVideo>, std::shared_ptr<const PlayerVideo>)>;

	/** @param ready Called, from one of our threads, when a frame has been made */
	DeckLinkQueue(int threads, Make make, std::function<void ()> ready);
	~DeckLinkQueue();

	DeckLinkQueue(DeckLinkQueue const&) = delete;
	DeckLinkQueue& operator=(DeckLinkQueue const&) = delete;

	/** Add the frame for a time, replacing any that we have for that time */
	void put(dcpomatic::DCPTime time, std::shared_ptr<const PlayerVideo> video, std::shared_ptr<const PlayerVideo> right_eye = {});
	/** Forget frames before from, and make only the first `frames' frames after it.
	 *  @param running true if from is moving on by itself, so that frames which cannot be made in time are skipped.
	 */
	void set_window(dcpomatic::DCPTime from, size_t frames, bool running);
	/** @return the frame for a time, if it has been made */
	boost::optional<Picture> picture(dcpomatic::DCPTime time) const;
	/** @return the frames at or after from which are ready and have not been given before, in time order */
	std::vector<std::pair<dcpomatic::DCPTime, Picture>> take_ready(dcpomatic::DCPTime from);
	/** Give all the frames again from take_ready() */
	void give_again();
	void clear();

private:
	struct Entry
	{
		/** Identifies this frame, as another may take its place before it is made */
		uint64_t serial = 0;
		/** These are dropped once the frame is made, as they keep their decoded images */
		std::shared_ptr<const PlayerVideo> video;
		std::shared_ptr<const PlayerVideo> right_eye;
		Picture picture;
		bool making = false;
		bool made = false;
		bool given = false;
	};

	void thread();
	std::map<dcpomatic::DCPTime, Entry>::iterator next_to_make();

	Make _make;
	std::function<void ()> _ready;

	mutable boost::mutex _mutex;
	boost::condition _condition;
	std::map<dcpomatic::DCPTime, Entry> _frames;
	uint64_t _serial = 0;
	dcpomatic::DCPTime _from;
	size_t _window = PAUSED_FRAMES;
	bool _running = false;
	/** How long the last frame took to make */
	dcpomatic::DCPTime _make_time;
	bool _stop = false;
	boost::thread_group _threads;
};


#endif
