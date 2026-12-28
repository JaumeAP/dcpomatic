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


#include "decklink_output.h"
#include "decklink-sdk/mac/DeckLinkAPI.h"
#include "lib/dcpomatic_log.h"
#include "lib/decklink_frame.h"
#include "lib/decklink_image.h"
#include "lib/film.h"
#include "lib/image.h"
#include "lib/player_video.h"
#include "lib/util.h"
#include <boost/bind/bind.hpp>
#include <chrono>
#include <stdexcept>


using std::make_pair;
using std::make_shared;
using std::pair;
using boost::optional;
using dcpomatic::DCPTime;
using std::runtime_error;
using std::shared_ptr;
using std::string;
using std::vector;


/** The most memory to use for frames made in advance */
static size_t constexpr LOOKAHEAD_BYTES = 600 * 1000 * 1000;


struct DeckLinkOutput::PixelFormat
{
	BMDPixelFormat id;
	int (*row_bytes)(int width);
	void (*pack)(Image const& image, dcp::Size frame, uint8_t* out, int out_row_bytes);
};


/** @return s as UTF-8, releasing it */
static string
take_string(CFStringRef s)
{
	char buffer[256];
	auto const ok = CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
	CFRelease(s);
	return ok ? buffer : "";
}


template <class T>
using ComPtr = std::unique_ptr<T, DeckLinkRelease>;


/** Call f with each device that can output video and its display name until f returns true.
 *  @return the output interface of the device that f returned true for, or nullptr.
 */
template <class F>
static ComPtr<IDeckLinkOutput>
find_output(F f)
{
	/* This returns nullptr when the Desktop Video driver is not installed */
	ComPtr<IDeckLinkIterator> iterator(CreateDeckLinkIteratorInstance());
	if (!iterator) {
		return {};
	}

	IDeckLink* raw = nullptr;
	while (iterator->Next(&raw) == S_OK) {
		ComPtr<IDeckLink> decklink(raw);
		IDeckLinkOutput* output = nullptr;
		CFStringRef name = nullptr;
		if (decklink->QueryInterface(IID_IDeckLinkOutput, reinterpret_cast<void**>(&output)) == S_OK) {
			ComPtr<IDeckLinkOutput> found(output);
			if (decklink->GetDisplayName(&name) == S_OK && f(take_string(name))) {
				return found;
			}
		}
	}

	return {};
}


/** @return the configuration interface of a device, or nullptr */
static ComPtr<IDeckLinkConfiguration>
configuration_of(IDeckLinkOutput* output)
{
	IDeckLinkConfiguration* configuration = nullptr;
	if (output->QueryInterface(IID_IDeckLinkConfiguration, reinterpret_cast<void**>(&configuration)) != S_OK) {
		return {};
	}
	return ComPtr<IDeckLinkConfiguration>(configuration);
}


vector<string>
DeckLinkOutput::devices()
{
	vector<string> names;
	find_output([&names](string const& name) {
		names.push_back(name);
		return false;
	});
	return names;
}


bool
DeckLinkOutput::supports_444(string const& device)
{
	auto output = find_output([&device](string const& name) { return name == device; });
	if (!output) {
		return false;
	}

	auto configuration = configuration_of(output.get());
	bool value = false;
	return configuration && configuration->GetFlag(bmdDeckLinkConfig444SDIVideoOutput, &value) == S_OK;
}


DeckLinkOutput::DeckLinkOutput(string const& device, Settings settings)
	: _settings(settings)
	, _anaglyph(settings.anaglyph)
	, _eyes(Eyes::LEFT)
	, _show_serial(0)
{
	_output = find_output([&device](string const& name) { return name == device; });
	if (!_output) {
		throw runtime_error(fmt::format("Could not find the Blackmagic device {}", device));
	}

	/* Set the link either way, so that a device left in dual link by an earlier run goes back to one cable */
	bool linked = false;
	_configuration = configuration_of(_output.get());
	if (_configuration) {
		linked = _configuration->SetInt(
			bmdDeckLinkConfigSDIOutputLinkConfiguration, settings.dual_link ? bmdLinkConfigurationDualLink : bmdLinkConfigurationSingleLink
			) == S_OK;
		if (settings.dual_link) {
			/* Without this the two cables may carry 4:2:2 */
			linked = linked && _configuration->SetFlag(bmdDeckLinkConfig444SDIVideoOutput, true) == S_OK;
		} else if (settings.rgb_444 && _configuration->SetFlag(bmdDeckLinkConfig444SDIVideoOutput, true) != S_OK) {
			LOG_ERROR_NC("The Blackmagic device cannot send RGB 4:4:4 on SDI");
		}
		/* Not every device has this */
		_configuration->SetFlag(bmdDeckLinkConfigLowLatencyVideoOutput, true);
	}
	if (settings.dual_link && !linked) {
		throw runtime_error(fmt::format("The Blackmagic device {} cannot output dual-link SDI", device));
	}

	/* Enough to decode 2K at its highest bit rate as fast as it is shown, leaving some cores for the preview */
	_queue = std::make_unique<DeckLinkQueue>(
		std::max(2U, boost::thread::hardware_concurrency() * 2 / 3),
		decklink_image,
		[this]() {
			dcpomatic::post(_context, [this]() {
				if (_origin) {
					schedule();
				} else {
					display_wanted();
				}
			});
		});

	_work.emplace(dcpomatic::make_work_guard(_context));
	_thread = boost::thread([this]() {
		start_of_thread("DeckLinkOutput");
		while (true) {
			try {
				_context.run();
				return;
			} catch (std::exception& e) {
				LOG_ERROR("Could not show a frame on the Blackmagic device: {}", e.what());
			}
		}
	});
}


DeckLinkOutput::~DeckLinkOutput()
{
	_work = boost::none;
	_context.stop();
	_thread.join();
	_queue.reset();
	stop_scheduled();

	if (_mode_size) {
		_output->DisableVideoOutput();
	}
}


optional<DeckLinkOutput::Size>
DeckLinkOutput::film_size_and_rate() const
{
	boost::mutex::scoped_lock lm(_mutex);
	return _film_size_and_rate;
}


/** @return the number of frames to make in advance while playing */
size_t
DeckLinkOutput::lookahead() const
{
	auto const film = film_size_and_rate();
	if (!film) {
		return DeckLinkQueue::PAUSED_FRAMES;
	}

	auto const frame_bytes = static_cast<size_t>(film->first.width) * film->first.height * 6;
	return std::clamp(LOOKAHEAD_BYTES / frame_bytes, DeckLinkQueue::PAUSED_FRAMES, DeckLinkQueue::MAXIMUM_FRAMES);
}


void
DeckLinkOutput::set_settings(Settings settings)
{
	_anaglyph = settings.anaglyph;
	dcpomatic::post(_context, [this, settings]() {
		/* Start again, so that every frame is made with the new settings */
		stop_scheduled();
		_settings = settings;
	});
}


void
DeckLinkOutput::set_film(shared_ptr<const Film> film)
{
	boost::mutex::scoped_lock lm(_mutex);
	if (film != _film) {
		_queue->clear();
		_film = film;
	}
	_film_size_and_rate = boost::none;
	if (film) {
		_film_size_and_rate = make_pair(film->frame_size(), film->video_frame_rate());
	}
}


void
DeckLinkOutput::set_eyes(Eyes eyes)
{
	_eyes = eyes;
}


void
DeckLinkOutput::buffer(shared_ptr<const PlayerVideo> video, DCPTime time)
{
	shared_ptr<const Film> film;
	{
		boost::mutex::scoped_lock lm(_mutex);
		film = _film;
	}

	bool const anaglyph = _anaglyph;
	auto const eyes = video->eyes();
	if (!film || (!anaglyph && eyes != Eyes::BOTH && eyes != _eyes)) {
		return;
	}

	shared_ptr<const PlayerVideo> copy = video->copy_for_size(film, film->frame_size());
	if (!anaglyph || eyes == Eyes::BOTH) {
		_queue->put(time, copy);
		return;
	}

	/* The Player gives the left eye of a frame and then its right eye */
	boost::mutex::scoped_lock lm(_mutex);
	if (eyes == Eyes::LEFT) {
		_left = make_pair(time, copy);
	} else if (_left && _left->first == time) {
		_queue->put(time, _left->second, copy);
	}
}


void
DeckLinkOutput::discard_buffered()
{
	boost::mutex::scoped_lock lm(_mutex);
	_left = boost::none;
	_queue->clear();
}


void
DeckLinkOutput::show(shared_ptr<const PlayerVideo> video, DCPTime time)
{
	shared_ptr<const Film> film;
	{
		boost::mutex::scoped_lock lm(_mutex);
		film = _film;
	}

	if (!film) {
		return;
	}

	/* The viewer's frames are sized for its window: make this one again at the DCP's size.  This is done here,
	 * in the thread which changes films and content, so that our thread only sees a copy of its own.
	 * An anaglyph needs both eyes, so it comes from the buffered frames.
	 */
	bool const from_queue = _anaglyph && video->eyes() != Eyes::BOTH;
	shared_ptr<const PlayerVideo> copy;
	if (!from_queue) {
		/* nullptr for black */
		copy = video->copy_for_size(film, film->frame_size());
	}

	auto const serial = ++_show_serial;
	dcpomatic::post(_context, [this, from_queue, copy, time, serial]() {
		if (_origin || serial != _show_serial) {
			return;
		}
		_queue->set_window(time, DeckLinkQueue::PAUSED_FRAMES, false);
		if (!from_queue) {
			_wanted = boost::none;
			if (set_mode()) {
				display(decklink_image(copy), time);
			}
		} else {
			display_when_made(time);
		}
	});
}


void
DeckLinkOutput::show_black()
{
	++_show_serial;
	dcpomatic::post(_context, [this]() {
		stop_scheduled();
		_wanted = boost::none;
		if (_mode_size) {
			display({}, {});
		}
	});
}


void
DeckLinkOutput::playing(DCPTime now, bool sound)
{
	auto const serial = ++_show_serial;
	auto const asked = std::chrono::steady_clock::now();
	dcpomatic::post(_context, [this, now, sound, serial, asked]() {
		/* Only the newest request counts: an old time would look like drift and restart the device */
		if (serial != _show_serial) {
			return;
		}
		if (sound) {
			_wanted = boost::none;
			auto const waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - asked);
			sync(now + DCPTime::from_seconds(waited.count()));
		} else {
			/* There is nothing to keep time with: follow the viewer */
			stop_scheduled();
			_queue->set_window(now, lookahead(), true);
			display_when_made(now);
		}
	});
}


void
DeckLinkOutput::stop_playing()
{
	dcpomatic::post(_context, [this]() { stop_scheduled(); });
}


void
DeckLinkOutput::display_when_made(DCPTime time)
{
	_wanted = time;
	display_wanted();
}


void
DeckLinkOutput::display_wanted()
{
	if (!_wanted) {
		return;
	}

	if (auto image = _queue->picture(*_wanted)) {
		if (set_mode()) {
			display(*image, *_wanted);
		}
		_wanted = boost::none;
	}
}


/** Start the device's scheduled playback, or restart it if it no longer matches the sound */
void
DeckLinkOutput::sync(DCPTime now)
{
	if (!set_mode()) {
		return;
	}

	/* The first frame still to be shown is offset from the sound */
	_queue->set_window(now - _settings.offset, lookahead(), true);

	if (_origin) {
		BMDTimeValue device_time = 0;
		double speed = 0;
		if (_output->GetScheduledStreamTime(DCPTime::HZ, &device_time, &speed) == S_OK) {
			auto const error = DCPTime(device_time) - (now - *_origin - _settings.offset);
			if (error.abs() <= DCPTime::from_frames(1, _mode_for->second)) {
				schedule();
				return;
			}
			LOG_WARNING("Restarting the Blackmagic device, which is {} ms from the sound", std::lrint(error.seconds() * 1000));
		}
		stop_scheduled();
	}

	_origin = now - _settings.offset;
	if (_output->StartScheduledPlayback(0, DCPTime::HZ, 1.0) != S_OK) {
		_origin = boost::none;
		throw runtime_error("could not start scheduled playback");
	}
	_queue->give_again();
	schedule();
}


/** Give the device any frames which are now ready */
void
DeckLinkOutput::schedule()
{
	if (!_origin || !_mode_for || !_mode_size) {
		return;
	}

	auto const duration = DCPTime::from_frames(1, _mode_for->second);
	for (auto const& ready: _queue->take_ready(*_origin)) {
		auto frame = make_frame(ready.second, ready.first);
		_output->ScheduleVideoFrame(frame.get(), (ready.first - *_origin).get(), duration.get(), DCPTime::HZ);
	}
}


void
DeckLinkOutput::stop_scheduled()
{
	if (_origin) {
		_output->StopScheduledPlayback(0, nullptr, DCPTime::HZ);
		_origin = boost::none;
	}
}


/** Enable the output in the smallest mode of the device that holds the film's frames, in 10-bit RGB or Y'CbCr.
 *  @return true if the output is enabled.
 */
bool
DeckLinkOutput::set_mode()
{
	static PixelFormat const r12l = { bmdFormat12BitRGBLE, r12l_row_bytes, pack_r12l };
	static PixelFormat const r210 = { bmdFormat10BitRGB, r210_row_bytes, pack_r210 };
	static PixelFormat const v210 = { bmdFormat10BitYUV, v210_row_bytes, pack_v210 };

	auto const film = film_size_and_rate();
	if (!film || !film->second) {
		return false;
	}
	if (_mode_for && *_mode_for == *film) {
		return static_cast<bool>(_mode_size);
	}
	_mode_for = film;
	auto const size = film->first;
	auto const frame_rate = film->second;

	vector<DeckLinkMode> modes;
	IDeckLinkDisplayModeIterator* raw_iterator = nullptr;
	if (_output->GetDisplayModeIterator(&raw_iterator) == S_OK) {
		ComPtr<IDeckLinkDisplayModeIterator> iterator(raw_iterator);
		IDeckLinkDisplayMode* raw_mode = nullptr;
		while (iterator->Next(&raw_mode) == S_OK) {
			ComPtr<IDeckLinkDisplayMode> mode(raw_mode);
			BMDTimeValue duration;
			BMDTimeScale scale;
			if (mode->GetFrameRate(&duration, &scale) == S_OK) {
				modes.push_back({mode->GetDisplayMode(), dcp::Size(mode->GetWidth(), mode->GetHeight()), duration, scale});
			}
		}
	}

	auto const mode = choose_decklink_mode(modes, size, frame_rate);
	/* A different frame size may well fit the mode that we already have */
	if (mode && _mode_size && mode->id == _mode_id) {
		return true;
	}

	stop_scheduled();
	if (_mode_size) {
		_output->DisableVideoOutput();
		_mode_size = boost::none;
	}

	if (!mode) {
		LOG_ERROR("The Blackmagic device has no mode for {}x{} at {} frames per second", size.width, size.height, frame_rate);
		return false;
	}

	/* RGB keeps all of the colour (on one link the driver's 4:4:4 setting says what SDI carries); SDI-only devices
	 * such as the Mini Monitor 4K may take only Y'CbCr.
	 */
	auto supports = [this, &mode](PixelFormat const& format, BMDSupportedVideoModeFlags flags) {
		BMDDisplayMode actual;
		bool supported = false;
		return _output->DoesSupportVideoMode(
			bmdVideoConnectionUnspecified, mode->id, format.id, bmdNoVideoOutputConversion, flags, &actual, &supported
			) == S_OK && supported;
	};

	if (_settings.dual_link) {
		if (!supports(r12l, bmdSupportedVideoModeSDIDualLink)) {
			LOG_ERROR("The Blackmagic device cannot output 12-bit RGB on dual link at {}x{}, {} frames per second", mode->size.width, mode->size.height, frame_rate);
			return false;
		}
		_format = &r12l;
	} else if (supports(r210, bmdSupportedVideoModeDefault)) {
		_format = &r210;
	} else if (supports(v210, bmdSupportedVideoModeDefault)) {
		_format = &v210;
	} else {
		LOG_ERROR("The Blackmagic device cannot output 10-bit RGB or Y'CbCr at {}x{}, {} frames per second", mode->size.width, mode->size.height, frame_rate);
		return false;
	}

	if (_output->EnableVideoOutput(mode->id, bmdVideoOutputFlagDefault) != S_OK) {
		LOG_ERROR_NC("Could not enable the output of the Blackmagic device");
		return false;
	}

	_mode_size = mode->size;
	_mode_id = mode->id;
	return true;
}


/** @return a frame for the device showing image, or black.
 *  @param time Time of the frame, if it is one of the film's.
 */
std::unique_ptr<IDeckLinkMutableVideoFrame, DeckLinkRelease>
DeckLinkOutput::make_frame(shared_ptr<const Image> image, optional<DCPTime> time)
{
	if (!image) {
		auto black = make_shared<Image>(AV_PIX_FMT_RGB48LE, *_mode_size, Image::Alignment::COMPACT);
		black->make_black();
		image = black;
	}

	if (_settings.burn_timecode && time) {
		auto burnt = make_shared<Image>(*image);
		burn_timecode(*burnt, time->timecode(_mode_for->second));
		image = burnt;
	}

	auto const row_bytes = _format->row_bytes(_mode_size->width);
	IDeckLinkMutableVideoFrame* raw = nullptr;
	if (_output->CreateVideoFrame(_mode_size->width, _mode_size->height, row_bytes, _format->id, bmdFrameFlagDefault, &raw) != S_OK) {
		throw runtime_error("could not create a frame");
	}
	std::unique_ptr<IDeckLinkMutableVideoFrame, DeckLinkRelease> frame(raw);

	void* bytes = nullptr;
	if (frame->GetBytes(&bytes) == S_OK) {
		_format->pack(*image, *_mode_size, static_cast<uint8_t*>(bytes), row_bytes);
	}

	return frame;
}


void
DeckLinkOutput::display(shared_ptr<const Image> image, optional<DCPTime> time)
{
	_output->DisplayVideoFrameSync(make_frame(image, time).get());
}
