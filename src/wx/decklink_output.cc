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
#include "lib/film.h"
#include "lib/image.h"
#include "lib/player_video.h"
#include "lib/util.h"
#include <boost/bind/bind.hpp>
#include <stdexcept>


using std::make_pair;
using boost::optional;
using dcpomatic::DCPTime;
using std::runtime_error;
using std::shared_ptr;
using std::string;
using std::vector;


/** @return s as UTF-8, releasing it */
static string
take_string(CFStringRef s)
{
	char buffer[256];
	auto const ok = CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
	CFRelease(s);
	return ok ? buffer : "";
}


/** Call f with each device that can output video and its display name until f returns true.
 *  @return the output interface of the device that f returned true for (which the caller must release), or nullptr.
 */
template <class F>
static IDeckLinkOutput*
find_output(F f)
{
	/* This returns nullptr when the Desktop Video driver is not installed */
	auto iterator = CreateDeckLinkIteratorInstance();
	if (!iterator) {
		return nullptr;
	}

	IDeckLinkOutput* found = nullptr;
	IDeckLink* decklink = nullptr;
	while (!found && iterator->Next(&decklink) == S_OK) {
		IDeckLinkOutput* output = nullptr;
		CFStringRef name = nullptr;
		if (decklink->QueryInterface(IID_IDeckLinkOutput, reinterpret_cast<void**>(&output)) == S_OK) {
			if (decklink->GetDisplayName(&name) == S_OK && f(take_string(name))) {
				found = output;
			} else {
				output->Release();
			}
		}
		decklink->Release();
	}

	iterator->Release();
	return found;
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

	bool supported = false;
	IDeckLinkConfiguration* configuration = nullptr;
	if (output->QueryInterface(IID_IDeckLinkConfiguration, reinterpret_cast<void**>(&configuration)) == S_OK) {
		bool value = false;
		supported = configuration->GetFlag(bmdDeckLinkConfig444SDIVideoOutput, &value) == S_OK;
		configuration->Release();
	}
	output->Release();
	return supported;
}


DeckLinkOutput::DeckLinkOutput(string const& device, Settings settings)
	: _settings(settings)
{
	_output = find_output([&device](string const& name) { return name == device; });
	if (!_output) {
		throw runtime_error(fmt::format("Could not find the Blackmagic device {}", device));
	}

	/* Set the link either way, so that a device left in dual link by an earlier run goes back to one cable */
	bool linked = false;
	if (_output->QueryInterface(IID_IDeckLinkConfiguration, reinterpret_cast<void**>(&_configuration)) == S_OK) {
		linked = _configuration->SetInt(
			bmdDeckLinkConfigSDIOutputLinkConfiguration, _settings.dual_link ? bmdLinkConfigurationDualLink : bmdLinkConfigurationSingleLink
			) == S_OK;
		if (_settings.dual_link) {
			/* Without this the two cables may carry 4:2:2 */
			linked = linked && _configuration->SetFlag(bmdDeckLinkConfig444SDIVideoOutput, true) == S_OK;
		} else if (_settings.rgb_444 && _configuration->SetFlag(bmdDeckLinkConfig444SDIVideoOutput, true) != S_OK) {
			LOG_ERROR_NC("The Blackmagic device cannot send RGB 4:4:4 on SDI");
		}
		/* Not every device has this */
		_configuration->SetFlag(bmdDeckLinkConfigLowLatencyVideoOutput, true);
	}
	if (_settings.dual_link && !linked) {
		if (_configuration) {
			_configuration->Release();
		}
		_output->Release();
		throw runtime_error(fmt::format("The Blackmagic device {} cannot output dual-link SDI", device));
	}

	/* Enough to decode 2K at its highest bit rate as fast as it is shown, leaving some cores for the preview */
	_queue = std::make_unique<DeckLinkQueue>(
		std::max(2U, boost::thread::hardware_concurrency() * 2 / 3),
		decklink_image,
		[this]() {
			boost::mutex::scoped_lock lm(_mutex);
			_frames_ready = true;
			_condition.notify_all();
		});

	_thread = boost::thread(boost::bind(&DeckLinkOutput::thread, this));
}


DeckLinkOutput::~DeckLinkOutput()
{
	{
		boost::mutex::scoped_lock lm(_mutex);
		_stop = true;
		_condition.notify_all();
	}
	_thread.join();
	_queue.reset();
	stop_scheduled();

	if (_mode_size) {
		_output->DisableVideoOutput();
	}
	if (_configuration) {
		_configuration->Release();
	}
	_output->Release();
}


DeckLinkOutput::Mode
DeckLinkOutput::mode() const
{
	boost::mutex::scoped_lock lm(_mutex);
	return _film ? Mode{_film->frame_size(), _film->video_frame_rate()} : Mode();
}


void
DeckLinkOutput::set_film(shared_ptr<const Film> film)
{
	boost::mutex::scoped_lock lm(_mutex);
	if (film != _film) {
		_queue->clear();
		_film = film;
	}
}


void
DeckLinkOutput::buffer(shared_ptr<const PlayerVideo> video, DCPTime time)
{
	shared_ptr<const Film> film;
	{
		boost::mutex::scoped_lock lm(_mutex);
		film = _film;
	}

	if (film) {
		_queue->put(time, video->copy_for_size(film, film->frame_size()));
	}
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
	 */
	auto const frame = Frame{video->copy_for_size(film, film->frame_size()), time};

	boost::mutex::scoped_lock lm(_mutex);
	_next = frame;
	_condition.notify_all();
}


void
DeckLinkOutput::show_black()
{
	boost::mutex::scoped_lock lm(_mutex);
	_next = Frame();
	_now = boost::none;
	_stop_playing = true;
	_condition.notify_all();
}


void
DeckLinkOutput::playing(DCPTime now)
{
	boost::mutex::scoped_lock lm(_mutex);
	_now = now;
	_condition.notify_all();
}


void
DeckLinkOutput::stop_playing()
{
	boost::mutex::scoped_lock lm(_mutex);
	_now = boost::none;
	_stop_playing = true;
	_condition.notify_all();
}


void
DeckLinkOutput::thread()
{
	start_of_thread("DeckLinkOutput");

	while (true) {
		optional<Frame> next;
		optional<DCPTime> now;
		bool stop_playing = false;
		bool ready = false;
		{
			boost::mutex::scoped_lock lm(_mutex);
			while (!_stop && !_next && !_now && !_stop_playing && !_frames_ready) {
				_condition.wait(lm);
			}
			if (_stop) {
				return;
			}
			std::swap(next, _next);
			std::swap(now, _now);
			std::swap(stop_playing, _stop_playing);
			std::swap(ready, _frames_ready);
		}

		try {
			if (stop_playing) {
				stop_scheduled();
			}
			if (next && !_origin) {
				display(*next);
			}
			if (now) {
				sync(*now);
			}
			if (ready) {
				schedule();
			}
		} catch (std::exception& e) {
			LOG_ERROR("Could not show a frame on the Blackmagic device: {}", e.what());
		}
	}
}


/** Start the device's scheduled playback, or restart it if it no longer matches the sound */
void
DeckLinkOutput::sync(DCPTime now)
{
	auto const film = mode();
	if (!film.frame_rate || !set_mode(film.size, film.frame_rate)) {
		return;
	}

	_queue->prune(now - DCPTime::from_seconds(1));

	if (_origin) {
		BMDTimeValue device_time = 0;
		double speed = 0;
		if (_output->GetScheduledStreamTime(DCPTime::HZ, &device_time, &speed) == S_OK) {
			auto const error = DCPTime(device_time) - (now - *_origin - _settings.offset);
			if (error.abs() <= DCPTime::from_frames(1, film.frame_rate)) {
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
		_output->ScheduleVideoFrame(frame, (ready.first - *_origin).get(), duration.get(), DCPTime::HZ);
		frame->Release();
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


/** Enable the output in the smallest mode of the device that holds size at frame_rate, in 10-bit RGB or Y'CbCr.
 *  @return true if the output is enabled.
 */
bool
DeckLinkOutput::set_mode(dcp::Size size, int frame_rate)
{
	auto const wanted = make_pair(size, frame_rate);
	if (_mode_for && *_mode_for == wanted) {
		return static_cast<bool>(_mode_size);
	}
	_mode_for = wanted;

	stop_scheduled();
	if (_mode_size) {
		_output->DisableVideoOutput();
		_mode_size = boost::none;
	}

	vector<DeckLinkMode> modes;
	IDeckLinkDisplayModeIterator* iterator = nullptr;
	if (_output->GetDisplayModeIterator(&iterator) == S_OK) {
		IDeckLinkDisplayMode* mode = nullptr;
		while (iterator->Next(&mode) == S_OK) {
			BMDTimeValue duration;
			BMDTimeScale scale;
			if (mode->GetFrameRate(&duration, &scale) == S_OK) {
				modes.push_back({mode->GetDisplayMode(), dcp::Size(mode->GetWidth(), mode->GetHeight()), duration, scale});
			}
			mode->Release();
		}
		iterator->Release();
	}

	auto const mode = choose_decklink_mode(modes, size, frame_rate);
	if (!mode) {
		LOG_ERROR("The Blackmagic device has no mode for {}x{} at {} frames per second", size.width, size.height, frame_rate);
		return false;
	}

	/* RGB keeps all of the colour (on one link the driver's 4:4:4 setting says what SDI carries); SDI-only devices
	 * such as the Mini Monitor 4K may take only Y'CbCr.
	 */
	auto supports = [this, &mode](BMDPixelFormat format, BMDSupportedVideoModeFlags flags) {
		BMDDisplayMode actual;
		bool supported = false;
		return _output->DoesSupportVideoMode(
			bmdVideoConnectionUnspecified, mode->id, format, bmdNoVideoOutputConversion, flags, &actual, &supported
			) == S_OK && supported;
	};

	if (_settings.dual_link) {
		if (!supports(bmdFormat12BitRGBLE, bmdSupportedVideoModeSDIDualLink)) {
			LOG_ERROR("The Blackmagic device cannot output 12-bit RGB on dual link at {}x{}, {} frames per second", mode->size.width, mode->size.height, frame_rate);
			return false;
		}
		_pixel_format = bmdFormat12BitRGBLE;
	} else if (supports(bmdFormat10BitRGB, bmdSupportedVideoModeDefault)) {
		_pixel_format = bmdFormat10BitRGB;
	} else if (supports(bmdFormat10BitYUV, bmdSupportedVideoModeDefault)) {
		_pixel_format = bmdFormat10BitYUV;
	} else {
		LOG_ERROR("The Blackmagic device cannot output 10-bit RGB or Y'CbCr at {}x{}, {} frames per second", mode->size.width, mode->size.height, frame_rate);
		return false;
	}

	if (_output->EnableVideoOutput(mode->id, bmdVideoOutputFlagDefault) != S_OK) {
		LOG_ERROR_NC("Could not enable the output of the Blackmagic device");
		return false;
	}

	_mode_size = mode->size;
	return true;
}


/** @return a frame for the device, showing image at time; the caller must release it */
IDeckLinkMutableVideoFrame*
DeckLinkOutput::make_frame(shared_ptr<const Image> image, DCPTime time)
{
	if (!image) {
		auto black = std::make_shared<Image>(AV_PIX_FMT_RGB48LE, *_mode_size, Image::Alignment::COMPACT);
		black->make_black();
		image = black;
	}

	auto const rate = _mode_for->second;
	auto const hmsf = time.split(rate);
	if (_settings.burn_timecode) {
		auto burnt = std::make_shared<Image>(*image);
		burn_timecode(*burnt, hmsf);
		image = burnt;
	}

	int row_bytes = 0;
	switch (_pixel_format) {
	case bmdFormat12BitRGBLE:
		row_bytes = r12l_row_bytes(_mode_size->width);
		break;
	case bmdFormat10BitRGB:
		row_bytes = r210_row_bytes(_mode_size->width);
		break;
	default:
		row_bytes = v210_row_bytes(_mode_size->width);
		break;
	}
	IDeckLinkMutableVideoFrame* frame = nullptr;
	if (_output->CreateVideoFrame(_mode_size->width, _mode_size->height, row_bytes, _pixel_format, bmdFrameFlagDefault, &frame) != S_OK) {
		throw runtime_error("could not create a frame");
	}

	void* bytes = nullptr;
	if (frame->GetBytes(&bytes) == S_OK) {
		auto out = static_cast<uint8_t*>(bytes);
		switch (_pixel_format) {
		case bmdFormat12BitRGBLE:
			pack_r12l(*image, *_mode_size, out, row_bytes);
			break;
		case bmdFormat10BitRGB:
			pack_r210(*image, *_mode_size, out, row_bytes);
			break;
		default:
			pack_v210(*image, *_mode_size, out, row_bytes);
			break;
		}
	}

	return frame;
}


void
DeckLinkOutput::display(Frame const& next)
{
	auto const film = mode();
	if (next.video && film.frame_rate) {
		set_mode(film.size, film.frame_rate);
	}
	if (!_mode_size) {
		return;
	}

	auto frame = make_frame(decklink_image(next.video), next.time);
	_output->DisplayVideoFrameSync(frame);
	frame->Release();
}
