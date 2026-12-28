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


#ifndef DCPOMATIC_PLAYER_DECKLINK_OUTPUT_H
#define DCPOMATIC_PLAYER_DECKLINK_OUTPUT_H


#include <boost/optional.hpp>
#include <boost/signals2.hpp>
#include <memory>
#include <string>


class DeckLinkOutput;
class FilmViewer;
class wxPreferencesPage;
class wxSize;
class wxWindow;


/** The player's side of DeckLinkOutput: also shows the player's video on the Blackmagic DeckLink device set in
 *  Config::player_decklink_output() (macOS only).
 */
class PlayerDeckLinkOutput
{
public:
	PlayerDeckLinkOutput(wxWindow* parent, FilmViewer& viewer);
	~PlayerDeckLinkOutput();

	PlayerDeckLinkOutput(PlayerDeckLinkOutput const&) = delete;
	PlayerDeckLinkOutput& operator=(PlayerDeckLinkOutput const&) = delete;

	/** Call when the configuration has changed */
	void config_changed();

	/** @return the preferences page that chooses the device */
	static wxPreferencesPage* preferences_page(wxSize const& panel_size, int border);

private:
	void setup();
	void update();

	wxWindow* _parent;
	FilmViewer& _viewer;
	std::unique_ptr<DeckLinkOutput> _output;
	/** The device _output was set up for */
	boost::optional<std::string> _device;
	/** Whether _output was set up for dual link */
	bool _dual_link = false;
	boost::signals2::scoped_connection _image_changed;
	boost::signals2::scoped_connection _cleared;
};


#endif
