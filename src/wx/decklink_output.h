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


#ifndef DCPOMATIC_DECKLINK_OUTPUT_H
#define DCPOMATIC_DECKLINK_OUTPUT_H


#include "lib/dcpomatic_time.h"
#include "lib/decklink_queue.h"
#include <dcp/types.h>
#include <boost/optional.hpp>
#include <boost/thread.hpp>
#include <boost/thread/condition.hpp>
#include <memory>
#include <string>
#include <vector>


class Film;
class IDeckLinkConfiguration;
class IDeckLinkMutableVideoFrame;
class Image;
class IDeckLinkOutput;
class PlayerVideo;


/** Shows a viewer's video, at full resolution, on the SDI or HDMI output of a Blackmagic DeckLink or UltraStudio
 *  device, through Blackmagic's Desktop Video driver (which must be installed; it is loaded when needed).
 *
 *  Audio does not go through this class.  While playing, frames are made in advance and scheduled on the
 *  device's clock, which is started to match the sound and restarted if it drifts from it by more than a
 *  frame; a device with a reference input, locked to the same generator as the sound card, does not drift.
 *  When not playing, the current frame is shown at once.
 */
class DeckLinkOutput
{
public:
	struct Settings
	{
		/** true to send 12-bit RGB over two SDI cables (SMPTE 372), false for one link */
		bool dual_link = false;
		/** true to send RGB 4:4:4 on one SDI link */
		bool rgb_444 = false;
		/** Delay of the picture after the sound while playing */
		dcpomatic::DCPTime offset;
		/** true to write the timecode on the picture */
		bool burn_timecode = false;
	};

	/** @param device Display name of the device, as devices() gives it.
	 *  Throws std::runtime_error if the driver is not installed, the device is not there or it cannot do dual link.
	 */
	DeckLinkOutput(std::string const& device, Settings settings);
	~DeckLinkOutput();

	DeckLinkOutput(DeckLinkOutput const&) = delete;
	DeckLinkOutput& operator=(DeckLinkOutput const&) = delete;

	/** @return the display names of the devices that can output video; empty if the driver is not installed */
	static std::vector<std::string> devices();
	/** @return true if the device can be told to send RGB 4:4:4 on SDI */
	static bool supports_444(std::string const& device);

	/** Set the film whose frames we will be given, or nullptr (from the GUI thread) */
	void set_film(std::shared_ptr<const Film> film);
	/** A frame which will be shown later has been decoded (from any thread) */
	void buffer(std::shared_ptr<const PlayerVideo> video, dcpomatic::DCPTime time);
	/** Show a frame now (from the GUI thread), unless we are playing; a frame with no content is black */
	void show(std::shared_ptr<const PlayerVideo> video, dcpomatic::DCPTime time);
	/** Show black (from any thread), if anything has been shown; this stops any playing */
	void show_black();
	/** The sound is being heard at this time (from the GUI thread) */
	void playing(dcpomatic::DCPTime now);
	/** Playing has stopped (from any thread) */
	void stop_playing();

private:
	struct Frame
	{
		/** Our own copy of the frame at the DCP's size, or nullptr for black */
		std::shared_ptr<const PlayerVideo> video;
		dcpomatic::DCPTime time;
	};

	struct Mode
	{
		dcp::Size size;
		int frame_rate = 0;
	};

	void thread();
	bool set_mode(dcp::Size size, int frame_rate);
	void display(Frame const& frame);
	void sync(dcpomatic::DCPTime now);
	void schedule();
	void stop_scheduled();
	IDeckLinkMutableVideoFrame* make_frame(std::shared_ptr<const Image> image, dcpomatic::DCPTime time);
	Mode mode() const;

	IDeckLinkOutput* _output = nullptr;
	/** Kept while we use the device, as what we set with it is undone when it is released */
	IDeckLinkConfiguration* _configuration = nullptr;
	Settings const _settings;

	/* These are used only by our thread */

	/** The size of the device's current mode, if its output is enabled */
	boost::optional<dcp::Size> _mode_size;
	/** The BMDPixelFormat of the current mode: 12-bit RGB on dual link; otherwise 10-bit RGB or,
	 *  if the device cannot take that, 10-bit Y'CbCr
	 */
	uint32_t _pixel_format = 0;
	/** The frame size and rate that the current mode, or the last attempt to find one, was for */
	boost::optional<std::pair<dcp::Size, int>> _mode_for;
	/** While playing, the film time which the device's clock calls zero */
	boost::optional<dcpomatic::DCPTime> _origin;

	/* These are shared */

	mutable boost::mutex _mutex;
	boost::condition _condition;
	std::shared_ptr<const Film> _film;
	boost::optional<Frame> _next;
	boost::optional<dcpomatic::DCPTime> _now;
	bool _stop_playing = false;
	bool _frames_ready = false;
	bool _stop = false;
	boost::thread _thread;
	std::unique_ptr<DeckLinkQueue> _queue;
};


#endif
