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
#include "lib/player_video.h"
#include "lib/util.h"
#include <boost/bind/bind.hpp>
#include <stdexcept>


using std::make_pair;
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


DeckLinkOutput::DeckLinkOutput(string const& device, bool dual_link)
	: _dual_link(dual_link)
{
	_output = find_output([&device](string const& name) { return name == device; });
	if (!_output) {
		throw runtime_error(fmt::format("Could not find the Blackmagic device {}", device));
	}

	/* Set the link either way, so that a device left in dual link by an earlier run goes back to one cable */
	IDeckLinkConfiguration* configuration = nullptr;
	bool linked = false;
	if (_output->QueryInterface(IID_IDeckLinkConfiguration, reinterpret_cast<void**>(&configuration)) == S_OK) {
		linked = configuration->SetInt(
			bmdDeckLinkConfigSDIOutputLinkConfiguration, dual_link ? bmdLinkConfigurationDualLink : bmdLinkConfigurationSingleLink
			) == S_OK;
		configuration->Release();
	}
	if (dual_link && !linked) {
		_output->Release();
		throw runtime_error(fmt::format("The Blackmagic device {} cannot output dual-link SDI", device));
	}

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

	if (_mode_size) {
		_output->DisableVideoOutput();
	}
	_output->Release();
}


void
DeckLinkOutput::show(shared_ptr<const PlayerVideo> video, shared_ptr<const Film> film)
{
	boost::mutex::scoped_lock lm(_mutex);
	_next_video = video;
	_next_film = film;
	_condition.notify_all();
}


void
DeckLinkOutput::thread()
{
	start_of_thread("DeckLinkOutput");

	while (true) {
		shared_ptr<const PlayerVideo> video;
		shared_ptr<const Film> film;
		{
			boost::mutex::scoped_lock lm(_mutex);
			while (!_stop && !_next_video) {
				_condition.wait(lm);
			}
			if (_stop) {
				return;
			}
			video = _next_video;
			film = _next_film;
			_next_video.reset();
			_next_film.reset();
		}

		try {
			display(video, film);
		} catch (std::exception& e) {
			LOG_ERROR("Could not show a frame on the Blackmagic device: {}", e.what());
		}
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

	/* RGB keeps all of the colour; SDI-only devices such as the Mini Monitor 4K may take only Y'CbCr */
	auto supports = [this, &mode](BMDPixelFormat format, BMDSupportedVideoModeFlags flags) {
		BMDDisplayMode actual;
		bool supported = false;
		return _output->DoesSupportVideoMode(
			bmdVideoConnectionUnspecified, mode->id, format, bmdNoVideoOutputConversion, flags, &actual, &supported
			) == S_OK && supported;
	};

	if (_dual_link) {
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


void
DeckLinkOutput::display(shared_ptr<const PlayerVideo> video, shared_ptr<const Film> film)
{
	/* The player's frames are sized for its window: make this one again at the DCP's size */
	auto full = video->shallow_copy();
	auto const size = film->frame_size();
	if (!full->reset_metadata(film, size) || !set_mode(size, film->video_frame_rate())) {
		return;
	}

	auto image = full->image(force(AV_PIX_FMT_RGB48LE), VideoRange::FULL, false);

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
		_output->DisplayVideoFrameSync(frame);
	}
	frame->Release();
}
