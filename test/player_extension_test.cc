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


#include "lib/config.h"
#include "lib/player_extension.h"
#include "test.h"
#include <dcp/util.h>
#include <boost/dll/runtime_symbol_info.hpp>
#include <boost/test/unit_test.hpp>


using std::string;
using boost::optional;


BOOST_AUTO_TEST_CASE(player_extension_settings_test)
{
	ConfigRestorer cr("build/test/player_extension_settings");
	boost::filesystem::remove_all("build/test/player_extension_settings");

	auto config = Config::instance();
	BOOST_CHECK(!config->player_extension_setting("atmos-server", "host"));

	config->set_player_extension_setting("atmos-server", "host", string("192.168.1.10"));
	config->set_player_extension_setting("decklink", "device", string("DeckLink 8K Pro"));
	config->set_player_extension_setting("decklink", "dual-link", string("1"));
	config->set_player_extension_setting("decklink", "dual-link", optional<string>());
	config->write();

	Config::drop();
	config = Config::instance();
	BOOST_CHECK_EQUAL(config->player_extension_setting("atmos-server", "host").get_value_or(""), "192.168.1.10");
	BOOST_CHECK_EQUAL(config->player_extension_setting("decklink", "device").get_value_or(""), "DeckLink 8K Pro");
	BOOST_CHECK(!config->player_extension_setting("decklink", "dual-link"));
	BOOST_CHECK(!config->player_extension_setting("decklink", "host"));
	BOOST_CHECK(!config->player_extension_setting("other", "host"));
}


/** The settings that the Atmos server and the Blackmagic output had before they were extensions are read into the
 *  extensions' settings.
 */
BOOST_AUTO_TEST_CASE(player_extension_settings_from_old_config_test)
{
	ConfigRestorer cr("build/test/player_extension_old_settings");
	boost::filesystem::remove_all("build/test/player_extension_old_settings");

	Config::instance()->write();
	auto const file = Config::config_write_file();
	Config::drop();

	{
		Editor editor(file);
		editor.replace(
			"</Config>",
			"<PlayerAtmosServerHost>10.0.0.5</PlayerAtmosServerHost>"
			"<PlayerDeckLinkOutput>UltraStudio 4K Extreme 3</PlayerDeckLinkOutput>"
			"<PlayerDeckLinkDualLink>1</PlayerDeckLinkDualLink>"
			"</Config>"
			);
	}

	auto config = Config::instance();
	BOOST_CHECK_EQUAL(config->player_extension_setting("atmos-server", "host").get_value_or(""), "10.0.0.5");
	BOOST_CHECK_EQUAL(config->player_extension_setting("decklink", "device").get_value_or(""), "UltraStudio 4K Extreme 3");
	BOOST_CHECK_EQUAL(config->player_extension_setting("decklink", "dual-link").get_value_or(""), "1");

	/* They are written back only as extension settings */
	config->write();
	auto const xml = dcp::file_to_string(file);
	BOOST_CHECK(xml.find("PlayerAtmosServerHost") == string::npos);
	BOOST_CHECK(xml.find("PlayerDeckLinkOutput") == string::npos);
	BOOST_CHECK(xml.find("<PlayerExtension Name=\"atmos-server\">") != string::npos);
}


BOOST_AUTO_TEST_CASE(player_extensions_load_test)
{
	/* No directory, and a directory without extensions: nothing is loaded and nothing fails */
	PlayerExtensions none;
	none.load("build/test/no_such_directory");
	BOOST_CHECK(none.get().empty());
	none.load("test/data");
	BOOST_CHECK(none.get().empty());

	/* The Atmos server extension as built */
	auto const directory = boost::dll::program_location().parent_path().parent_path() / "src" / "extensions";
	PlayerExtensions built;
	built.load(directory);
	bool atmos = false;
	for (auto extension: built.get()) {
		atmos = atmos || extension->name() == "atmos-server";
	}
	BOOST_CHECK(atmos);
}
