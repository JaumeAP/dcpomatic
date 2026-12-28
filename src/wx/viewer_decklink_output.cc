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
	_config_changed = Config::instance()->Changed.connect(boost::bind(&ViewerDeckLinkOutput::config_changed, this));
	setup();
}


ViewerDeckLinkOutput::~ViewerDeckLinkOutput() = default;


void
ViewerDeckLinkOutput::config_changed()
{
	auto config = Config::instance();
	if (config->decklink_output() != _device || config->decklink_dual_link() != _dual_link) {
		setup();
	}
}


void
ViewerDeckLinkOutput::setup()
{
	_output.reset();

	_device = Config::instance()->decklink_output();
	_dual_link = Config::instance()->decklink_dual_link();
	if (!_device) {
		return;
	}

	try {
		_output = make_unique<DeckLinkOutput>(*_device, _dual_link);
	} catch (std::exception& e) {
		error_dialog(_parent, wxString::Format(_("Could not show video on the Blackmagic device %s."), std_to_wx(*_device)), std_to_wx(e.what()));
		return;
	}

	update();
}


/** Show the frame that the viewer is showing on the Blackmagic device too, if there is one */
void
ViewerDeckLinkOutput::update()
{
	if (!_output) {
		return;
	}

	auto film = _viewer.film();
	auto image = _viewer.last_image();
	/* The GL thread may give us a last frame of a film which has just been closed or emptied */
	if (film && film->length() != dcpomatic::DCPTime() && image) {
		_output->show(image, film);
	} else {
		_output->show_black();
	}
}
