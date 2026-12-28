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


#ifndef DCPOMATIC_VIEWER_DECKLINK_OUTPUT_H
#define DCPOMATIC_VIEWER_DECKLINK_OUTPUT_H


#include "decklink_output.h"
#include "lib/change_signaller.h"
#include <boost/optional.hpp>
#include <boost/signals2.hpp>
#include <boost/thread/mutex.hpp>
#include <memory>
#include <string>


class Film;
class FilmViewer;
class wxWindow;


/** Also shows the video of a FilmViewer on the Blackmagic DeckLink device set in
 *  Config::decklink_output() (macOS only).
 */
class ViewerDeckLinkOutput
{
public:
	ViewerDeckLinkOutput(wxWindow* parent, FilmViewer& viewer);
	~ViewerDeckLinkOutput();

	ViewerDeckLinkOutput(ViewerDeckLinkOutput const&) = delete;
	ViewerDeckLinkOutput& operator=(ViewerDeckLinkOutput const&) = delete;

private:
	/** Shared with the butler's thread, which may still be in our slot as we are destroyed */
	struct Device
	{
		boost::mutex mutex;
		std::unique_ptr<DeckLinkOutput> output;
	};

	void config_changed();
	void setup();
	void rebuffer();
	void update();
	void stopped();
	void content_changed(ChangeType type, int property, bool frequent);

	wxWindow* _parent;
	FilmViewer& _viewer;
	std::shared_ptr<Device> _device_output = std::make_shared<Device>();
	/** The settings that the output was set up for */
	boost::optional<std::string> _device;
	DeckLinkOutput::Settings _settings;
	boost::signals2::scoped_connection _image_changed;
	boost::signals2::scoped_connection _buffered;
	boost::signals2::scoped_connection _eyes_changed;
	boost::signals2::scoped_connection _stopped;
	boost::signals2::scoped_connection _config_changed;
	/** The film whose content changes we are watching */
	std::shared_ptr<const Film> _film;
	boost::signals2::scoped_connection _content_changed;
};


#endif
