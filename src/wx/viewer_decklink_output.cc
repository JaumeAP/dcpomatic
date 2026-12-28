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


#include "decklink_output.h"
#include "film_viewer.h"
#include "viewer_decklink_output.h"
#include "wx_util.h"
#include "lib/config.h"
#include "lib/film.h"
#include <boost/bind/bind.hpp>


using std::make_unique;


ViewerDeckLinkOutput::ViewerDeckLinkOutput(wxWindow* parent, FilmViewer& viewer)
	: _parent(parent)
	, _viewer(viewer)
{
	_image_changed = _viewer.ImageChanged.connect(boost::bind(&ViewerDeckLinkOutput::update, this));
	_stopped = _viewer.Stopped.connect(boost::bind(&ViewerDeckLinkOutput::stopped, this));
	_buffered = _viewer.Buffered.connect([device = _device_output](std::shared_ptr<PlayerVideo> video, dcpomatic::DCPTime time) {
		boost::mutex::scoped_lock lm(device->mutex);
		if (device->output) {
			device->output->buffer(video, time);
		}
	});
	_config_changed = Config::instance()->Changed.connect(boost::bind(&ViewerDeckLinkOutput::config_changed, this));
	setup();
}


ViewerDeckLinkOutput::~ViewerDeckLinkOutput() = default;


void
ViewerDeckLinkOutput::config_changed()
{
	auto config = Config::instance();
	if (
		config->decklink_output() != _device || config->decklink_dual_link() != _dual_link ||
		config->decklink_444() != _rgb_444 || config->decklink_offset() != _offset ||
		config->decklink_burn_timecode() != _burn_timecode
	   ) {
		setup();
	}
}


void
ViewerDeckLinkOutput::setup()
{
	std::unique_ptr<DeckLinkOutput> old;
	{
		boost::mutex::scoped_lock lm(_device_output->mutex);
		std::swap(old, _device_output->output);
	}
	/* Let go of the device before we take it again */
	old.reset();

	auto config = Config::instance();
	_device = config->decklink_output();
	_dual_link = config->decklink_dual_link();
	_rgb_444 = config->decklink_444();
	_offset = config->decklink_offset();
	_burn_timecode = config->decklink_burn_timecode();
	if (!_device) {
		return;
	}

	DeckLinkOutput::Settings settings;
	settings.dual_link = _dual_link;
	settings.rgb_444 = _rgb_444;
	settings.offset = dcpomatic::DCPTime::from_seconds(_offset / 1000.0);
	settings.burn_timecode = _burn_timecode;

	try {
		auto output = make_unique<DeckLinkOutput>(*_device, settings);
		output->set_film(_viewer.film());
		boost::mutex::scoped_lock lm(_device_output->mutex);
		_device_output->output = std::move(output);
	} catch (std::exception& e) {
		error_dialog(_parent, wxString::Format(_("Could not show video on the Blackmagic device %s."), std_to_wx(*_device)), std_to_wx(e.what()));
		return;
	}

	if (_viewer.film() && _viewer.film()->length() != dcpomatic::DCPTime()) {
		/* Get the frames which are already buffered again, so that we have them */
		_viewer.seek(_viewer.position(), true);
	}
	update();
}


/** Follow what the viewer is showing */
void
ViewerDeckLinkOutput::update()
{
	/* Only the GUI thread changes output, so it can be read here without the mutex */
	auto output = _device_output->output.get();
	if (!output) {
		return;
	}

	auto film = _viewer.film();
	output->set_film(film);
	auto image = _viewer.last_image();
	/* The GL thread may give us a last frame of a film which has just been closed or emptied */
	if (!film || film->length() == dcpomatic::DCPTime() || !image) {
		output->show_black();
	} else if (_viewer.playing()) {
		output->playing(_viewer.time());
	} else {
		output->show(image, _viewer.position());
	}
}


void
ViewerDeckLinkOutput::stopped()
{
	if (auto output = _device_output->output.get()) {
		output->stop_playing();
		update();
	}
}
