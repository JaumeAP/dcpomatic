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


#include <dcp/types.h>
#include <boost/optional.hpp>
#include <boost/thread.hpp>
#include <boost/thread/condition.hpp>
#include <memory>
#include <string>
#include <vector>


class Film;
class IDeckLinkConfiguration;
class IDeckLinkOutput;
class PlayerVideo;


/** Shows the player's video, at full resolution, on the SDI or HDMI output of a Blackmagic DeckLink or UltraStudio
 *  device, through Blackmagic's Desktop Video driver (which must be installed; it is loaded when needed).
 *
 *  Audio reaches the device through the CoreAudio device "Blackmagic Audio" that the driver adds, chosen in the
 *  sound preferences.
 *
 *  shortcut: frames are shown as the player shows them (DisplayVideoFrameSync), so the output lags the
 *  player's audio by the time it takes to decode a full-resolution frame (the player's audio delay preference
 *  compensates it); schedule frames on the device's clock if the lag varies too much.
 */
class DeckLinkOutput
{
public:
	/** @param device Display name of the device, as devices() gives it.
	 *  @param dual_link true to send 12-bit RGB over two SDI cables (SMPTE 372), false for one link.
	 *  Throws std::runtime_error if the driver is not installed, the device is not there or it cannot do dual link.
	 */
	DeckLinkOutput(std::string const& device, bool dual_link);
	~DeckLinkOutput();

	DeckLinkOutput(DeckLinkOutput const&) = delete;
	DeckLinkOutput& operator=(DeckLinkOutput const&) = delete;

	/** @return the display names of the devices that can output video; empty if the driver is not installed */
	static std::vector<std::string> devices();

	/** Show a frame (from the GUI thread); a frame that is still waiting to be shown is dropped.
	 *  A frame with no content is shown as black.
	 */
	void show(std::shared_ptr<const PlayerVideo> video, std::shared_ptr<const Film> film);
	/** Show black (from any thread), if anything has been shown */
	void show_black();

private:
	struct Frame
	{
		/** Our own copy of the frame at the DCP's size, or nullptr for black */
		std::shared_ptr<const PlayerVideo> video;
		dcp::Size size;
		/** Frame rate of the film, or 0 to stay in the current mode */
		int frame_rate = 0;
	};

	void thread();
	void display(Frame const& frame);
	bool set_mode(dcp::Size size, int frame_rate);

	IDeckLinkOutput* _output = nullptr;
	/** Kept while we use the device, as what we set with it is undone when it is released */
	IDeckLinkConfiguration* _configuration = nullptr;
	bool _dual_link;

	/** The size of the device's current mode, if its output is enabled */
	boost::optional<dcp::Size> _mode_size;
	/** The BMDPixelFormat of the current mode: 12-bit RGB on dual link; otherwise 10-bit RGB or,
	 *  if the device cannot take that, 10-bit Y'CbCr
	 */
	uint32_t _pixel_format = 0;
	/** The frame size and rate that the current mode, or the last attempt to find one, was for */
	boost::optional<std::pair<dcp::Size, int>> _mode_for;

	boost::mutex _mutex;
	boost::condition _condition;
	boost::optional<Frame> _next;
	bool _stop = false;
	boost::thread _thread;
};


#endif
