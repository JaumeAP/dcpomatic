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


#include "cross.h"
#include "dcpomatic_log.h"
#include "player_extension.h"
#include <boost/dll/shared_library.hpp>
#include <algorithm>
#include <cstdlib>


using std::string;
using std::unique_ptr;
using std::vector;


PlayerExtensions* PlayerExtensions::_instance = nullptr;


struct PlayerExtensions::Loaded
{
	/* Declared before extension so that the extension is destroyed before its library is unloaded */
	boost::dll::shared_library library;
	unique_ptr<PlayerExtension> extension;
};


PlayerExtensions::PlayerExtensions() = default;
PlayerExtensions::~PlayerExtensions() = default;


void
PlayerExtensions::load(boost::filesystem::path const& directory)
{
	boost::system::error_code ec;
	if (!boost::filesystem::is_directory(directory, ec)) {
		return;
	}

	vector<boost::filesystem::path> files;
	for (auto const& entry: boost::filesystem::directory_iterator(directory, ec)) {
		if (entry.path().extension() == boost::dll::shared_library::suffix()) {
			files.push_back(entry.path());
		}
	}
	std::sort(files.begin(), files.end());

	for (auto const& file: files) {
		try {
			auto loaded = std::make_unique<Loaded>();
			loaded->library.load(file.string());
			if (!loaded->library.has("dcpomatic_player_extension_create")) {
				LOG_GENERAL("{} is not a player extension", file.string());
				continue;
			}
			loaded->extension.reset(loaded->library.get<PlayerExtensionCreate>("dcpomatic_player_extension_create")());
			if (!loaded->extension) {
				continue;
			}
			LOG_GENERAL("Loaded player extension {} from {}", loaded->extension->name(), file.string());
			_loaded.push_back(std::move(loaded));
		} catch (std::exception& e) {
			LOG_ERROR("Could not load player extension {}: {}", file.string(), e.what());
		}
	}
}


vector<PlayerExtension*>
PlayerExtensions::get() const
{
	vector<PlayerExtension*> extensions;
	for (auto const& loaded: _loaded) {
		extensions.push_back(loaded->extension.get());
	}
	return extensions;
}


PlayerExtensions*
PlayerExtensions::instance()
{
	if (!_instance) {
		_instance = new PlayerExtensions();
	}
	return _instance;
}


boost::filesystem::path
PlayerExtensions::directory()
{
	if (auto env = getenv("DCPOMATIC_PLAYER_EXTENSIONS")) {
		return env;
	}

#if defined(DCPOMATIC_OSX)
	return directory_containing_executable().parent_path() / "PlugIns";
#elif defined(DCPOMATIC_WINDOWS)
	return directory_containing_executable() / "extensions";
#else
	return directory_containing_executable().parent_path() / "lib" / "dcpomatic2" / "extensions";
#endif
}
