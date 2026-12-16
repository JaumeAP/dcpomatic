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


#ifndef DCPOMATIC_PLAYER_EXTENSION_H
#define DCPOMATIC_PLAYER_EXTENSION_H


#include <boost/filesystem.hpp>
#include <memory>
#include <string>
#include <vector>


class FilmViewer;
class wxPreferencesPage;
class wxSize;
class wxWindow;


/** @class PlayerExtension
 *  @brief An optional part of the player, built as its own shared library and used only if that library is there.
 *
 *  The library exports an extern "C" function called dcpomatic_player_extension_create (see
 *  PlayerExtensionCreate) which makes one. Extensions are built with the player: this interface is C++ and is
 *  not stable between versions.
 */
class PlayerExtension
{
public:
	virtual ~PlayerExtension() = default;

	/** @return the name of this extension, which is also the name its settings are kept under in Config */
	virtual std::string name() const = 0;

	/** Called once, when the player's main window is made.
	 *  @param parent Window for any dialogues.
	 *  @param viewer The player's viewer, whose signals the extension may connect to.
	 */
	virtual void start(wxWindow* parent, FilmViewer& viewer) = 0;

	/** Called when the player has set up a new film to play (FilmViewer::film() is then the new one) */
	virtual void film_changed() {}

	/** Called when the configuration has been changed in the preferences */
	virtual void config_changed() {}

	/** @return a page for the preferences dialogue (which takes ownership of it), or nullptr */
	virtual wxPreferencesPage* preferences_page(wxSize const&, int) {
		return nullptr;
	}
};


typedef PlayerExtension* (PlayerExtensionCreate)();


/** @class PlayerExtensions
 *  @brief The player extensions that have been loaded.
 */
class PlayerExtensions
{
public:
	PlayerExtensions();
	~PlayerExtensions();

	PlayerExtensions(PlayerExtensions const&) = delete;
	PlayerExtensions& operator=(PlayerExtensions const&) = delete;

	/** Load every extension in a directory; a file that is not one is logged and skipped */
	void load(boost::filesystem::path const& directory);

	std::vector<PlayerExtension*> get() const;

	static PlayerExtensions* instance();

	/** @return the directory that the player loads its extensions from: DCPOMATIC_PLAYER_EXTENSIONS if it is set,
	 *  otherwise the PlugIns folder of the macOS bundle, or extensions/ next to the executable on Windows, or
	 *  lib/dcpomatic2/extensions next to the bin folder on Linux.
	 */
	static boost::filesystem::path directory();

private:
	struct Loaded;
	std::vector<std::unique_ptr<Loaded>> _loaded;

	static PlayerExtensions* _instance;
};


#endif
