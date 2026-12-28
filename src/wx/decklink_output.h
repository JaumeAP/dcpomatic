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
#include "lib/io_context.h"
#include "lib/types.h"
#include <dcp/types.h>
#include <boost/optional.hpp>
#include <boost/thread.hpp>
#include <atomic>
#include <memory>
#include <string>
#include <vector>


class Film;
class IDeckLinkConfiguration;
class IDeckLinkMutableVideoFrame;
class Image;
class IDeckLinkOutput;
class PlayerVideo;


/** Releases a COM interface of the DeckLink SDK */
struct DeckLinkRelease
{
	template <class T>
	void operator()(T* p) const {
		p->Release();
	}
};


/** Shows a viewer's video, at full resolution, on the SDI or HDMI output of a Blackmagic DeckLink or UltraStudio
 *  device, through Blackmagic's Desktop Video driver (which must be installed; it is loaded when needed).
 *
 *  Audio does not go through this class.  While playing, frames are made in advance and scheduled on the
 *  device's clock, which is started to match the sound and restarted if it drifts from it by more than a
 *  frame; a device with a reference input, locked to the same generator as the sound card, does not drift.
 *  When not playing, or playing without sound, the current frame is shown at once.
 *
 *  3D films are shown as one eye, in 2D, or as a red/cyan anaglyph of both.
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
		/** true to show 3D films as red/cyan anaglyph */
		bool anaglyph = false;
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

	/** Change the offset, timecode and anaglyph settings; the others need a new object.  After a change of
	 *  anaglyph the viewer must buffer its frames again.
	 */
	void set_settings(Settings settings);
	/** Set the film whose frames we will be given, or nullptr (from the GUI thread) */
	void set_film(std::shared_ptr<const Film> film);
	/** Set the eye of 3D films to show in 2D */
	void set_eyes(Eyes eyes);
	/** A frame which will be shown later has been decoded (from any thread) */
	void buffer(std::shared_ptr<const PlayerVideo> video, dcpomatic::DCPTime time);
	/** Forget all the frames given to buffer() */
	void discard_buffered();
	/** Show a frame now; a frame with no content is black (from the GUI thread) */
	void show(std::shared_ptr<const PlayerVideo> video, dcpomatic::DCPTime time);
	/** Show black (from any thread), if anything has been shown; this stops any playing */
	void show_black();
	/** The viewer is at this time (from the GUI thread).
	 *  @param sound true if this is the time of the sound being heard.
	 */
	void playing(dcpomatic::DCPTime now, bool sound);
	/** Playing has stopped (from any thread) */
	void stop_playing();

private:
	struct PixelFormat;

	using Size = std::pair<dcp::Size, int>;

	void display(std::shared_ptr<const Image> image, boost::optional<dcpomatic::DCPTime> time);
	void display_when_made(dcpomatic::DCPTime time);
	void display_wanted();
	void sync(dcpomatic::DCPTime now);
	void schedule();
	void stop_scheduled();
	bool set_mode();
	size_t lookahead() const;
	boost::optional<Size> film_size_and_rate() const;
	std::unique_ptr<IDeckLinkMutableVideoFrame, DeckLinkRelease> make_frame(std::shared_ptr<const Image> image, boost::optional<dcpomatic::DCPTime> time);

	std::unique_ptr<IDeckLinkOutput, DeckLinkRelease> _output;
	/** Kept while we use the device, as what we set with it is undone when it is released */
	std::unique_ptr<IDeckLinkConfiguration, DeckLinkRelease> _configuration;

	/* These are used only by our thread */

	Settings _settings;
	/** The size of the device's current mode, if its output is enabled */
	boost::optional<dcp::Size> _mode_size;
	/** The BMDDisplayMode of the current mode */
	uint32_t _mode_id = 0;
	/** The pixel format of the current mode: 12-bit RGB on dual link; otherwise 10-bit RGB or,
	 *  if the device cannot take that, 10-bit Y'CbCr
	 */
	PixelFormat const* _format = nullptr;
	/** The frame size and rate that the current mode, or the last attempt to find one, was for */
	boost::optional<Size> _mode_for;
	/** While playing, the film time which the device's clock calls zero */
	boost::optional<dcpomatic::DCPTime> _origin;
	/** A frame to show as soon as it has been made */
	boost::optional<dcpomatic::DCPTime> _wanted;

	/* These are shared */

	mutable boost::mutex _mutex;
	std::shared_ptr<const Film> _film;
	boost::optional<Size> _film_size_and_rate;
	/** The left eye of an anaglyph, waiting for its right eye */
	boost::optional<std::pair<dcpomatic::DCPTime, std::shared_ptr<const PlayerVideo>>> _left;
	std::atomic<bool> _anaglyph;
	std::atomic<Eyes> _eyes;
	/** Number of the last request to show a frame, so that older ones can be skipped */
	std::atomic<uint64_t> _show_serial;

	dcpomatic::io_context _context;
	boost::optional<dcpomatic::work_guard> _work;
	boost::thread _thread;
	std::unique_ptr<DeckLinkQueue> _queue;
};


#endif
