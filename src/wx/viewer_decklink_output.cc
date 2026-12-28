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


#include "film_viewer.h"
#include "viewer_decklink_output.h"
#include "wx_util.h"
#include "lib/config.h"
#include "lib/film.h"
#include "lib/video_content.h"
#include <boost/bind/bind.hpp>


using std::make_unique;
using namespace boost::placeholders;


ViewerDeckLinkOutput::ViewerDeckLinkOutput(wxWindow* parent, FilmViewer& viewer)
	: _parent(parent)
	, _viewer(viewer)
{
	_image_changed = _viewer.ImageChanged.connect(boost::bind(&ViewerDeckLinkOutput::update, this));
	_stopped = _viewer.Stopped.connect(boost::bind(&ViewerDeckLinkOutput::stopped, this));
	_buffered = _viewer.Buffered.connect([device = _device_output](std::shared_ptr<PlayerVideo> video, dcpomatic::DCPTime time) {
		boost::mutex::scoped_lock lm(device->mutex);
		if (!device->output) {
			return;
		}
		if (video) {
			device->output->buffer(video, time);
		} else {
			device->output->discard_buffered();
		}
	});
	_eyes_changed = _viewer.EyesChanged.connect([this](Eyes eyes) {
		if (auto output = _device_output->output.get()) {
			output->set_eyes(eyes);
		}
	});
	_config_changed = Config::instance()->Changed.connect(boost::bind(&ViewerDeckLinkOutput::config_changed, this));
	setup();
}


ViewerDeckLinkOutput::~ViewerDeckLinkOutput()
{
	/* The butler's thread may be in our slot, holding Device; do not leave it to destroy the output */
	std::unique_ptr<DeckLinkOutput> old;
	boost::mutex::scoped_lock lm(_device_output->mutex);
	std::swap(old, _device_output->output);
}


static DeckLinkOutput::Settings
settings_from_config()
{
	auto config = Config::instance();
	DeckLinkOutput::Settings settings;
	settings.dual_link = config->decklink_dual_link();
	settings.rgb_444 = config->decklink_444();
	settings.offset = dcpomatic::DCPTime::from_seconds(config->decklink_offset() / 1000.0);
	settings.burn_timecode = config->decklink_burn_timecode();
	settings.anaglyph = config->decklink_anaglyph();
	return settings;
}


void
ViewerDeckLinkOutput::config_changed()
{
	auto const settings = settings_from_config();
	if (
		Config::instance()->decklink_output() != _device ||
		settings.dual_link != _settings.dual_link || settings.rgb_444 != _settings.rgb_444
	   ) {
		setup();
		return;
	}

	auto const anaglyph_changed = settings.anaglyph != _settings.anaglyph;
	if (!anaglyph_changed && settings.offset == _settings.offset && settings.burn_timecode == _settings.burn_timecode) {
		return;
	}

	_settings = settings;
	if (auto output = _device_output->output.get()) {
		output->set_settings(settings);
		if (anaglyph_changed) {
			rebuffer();
		}
		update();
	}
}


/** Get the frames which are already buffered again, so that the output has them */
void
ViewerDeckLinkOutput::rebuffer()
{
	if (_viewer.film() && _viewer.film()->length() != dcpomatic::DCPTime()) {
		_viewer.seek(_viewer.position(), true);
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

	_device = Config::instance()->decklink_output();
	_settings = settings_from_config();
	if (!_device) {
		return;
	}

	try {
		auto output = make_unique<DeckLinkOutput>(*_device, _settings);
		output->set_film(_viewer.film());
		output->set_eyes(_viewer.eyes());
		boost::mutex::scoped_lock lm(_device_output->mutex);
		_device_output->output = std::move(output);
	} catch (std::exception& e) {
		error_dialog(_parent, wxString::Format(_("Could not show video on the Blackmagic device %s."), std_to_wx(*_device)), std_to_wx(e.what()));
		return;
	}

	rebuffer();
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
	if (film != _film) {
		_film = film;
		_content_changed.disconnect();
		if (film) {
			_content_changed = film->ContentChange.connect(boost::bind(&ViewerDeckLinkOutput::content_changed, this, _1, _2, _3));
		}
	}
	auto image = _viewer.last_image();
	/* The GL thread may give us a last frame of a film which has just been closed or emptied */
	if (!film || film->length() == dcpomatic::DCPTime() || !image) {
		output->show_black();
	} else if (_viewer.playing()) {
		output->playing(_viewer.time(), static_cast<bool>(_viewer.audio_time()));
	} else {
		output->show(image, _viewer.position());
	}
}


void
ViewerDeckLinkOutput::content_changed(ChangeType type, int property, bool frequent)
{
	/* The viewer does not buffer its frames again after a crop change, but an anaglyph which is not
	 * being played is made from them.
	 */
	if (
		type == ChangeType::DONE && property == VideoContentProperty::CROP && !frequent &&
		_settings.anaglyph && !_viewer.playing() && _viewer.film() && _viewer.film()->three_d() && _device_output->output
	   ) {
		rebuffer();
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
