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
class IDeckLinkOutput;
class PlayerVideo;


/** Shows the player's video, at full resolution, on the SDI or HDMI output of a Blackmagic DeckLink or UltraStudio
 *  device, through Blackmagic's Desktop Video driver (which must be installed; it is loaded when needed).
 *
 *  shortcut: frames are shown as the player shows them (DisplayVideoFrameSync), so the output lags the
 *  player's audio by the time it takes to decode a full-resolution frame, and there is no audio on the output;
 *  schedule frames on the device's clock and play the audio through it if the lag matters.
 */
class DeckLinkOutput
{
public:
	/** @param device Display name of the device, as devices() gives it.
	 *  Throws std::runtime_error if the driver is not installed or the device is not there.
	 */
	explicit DeckLinkOutput(std::string const& device);
	~DeckLinkOutput();

	DeckLinkOutput(DeckLinkOutput const&) = delete;
	DeckLinkOutput& operator=(DeckLinkOutput const&) = delete;

	/** @return the display names of the devices that can output video; empty if the driver is not installed */
	static std::vector<std::string> devices();

	/** Show a frame (from any thread); a frame that is still waiting to be shown is dropped */
	void show(std::shared_ptr<const PlayerVideo> video, std::shared_ptr<const Film> film);

private:
	void thread();
	void display(std::shared_ptr<const PlayerVideo> video, std::shared_ptr<const Film> film);
	bool set_mode(dcp::Size size, int frame_rate);

	IDeckLinkOutput* _output = nullptr;

	/** The size of the device's current mode, if its output is enabled */
	boost::optional<dcp::Size> _mode_size;
	/** The frame size and rate that the current mode, or the last attempt to find one, was for */
	boost::optional<std::pair<dcp::Size, int>> _mode_for;

	boost::mutex _mutex;
	boost::condition _condition;
	std::shared_ptr<const PlayerVideo> _next_video;
	std::shared_ptr<const Film> _next_film;
	bool _stop = false;
	boost::thread _thread;
};


#endif
