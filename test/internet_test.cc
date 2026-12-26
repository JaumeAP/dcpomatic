/*
    Copyright (C) 2026 Carl Hetherington <cth@carlh.net>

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


#include "lib/http_server.h"
#include "lib/internet.h"
#include <fmt/format.h>
#include <boost/bind/bind.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/thread.hpp>


using std::string;
using boost::optional;


/** Check that a user name and password in a URL are not in the error when a download fails */
BOOST_AUTO_TEST_CASE(no_login_in_download_error_test)
{
	auto load = [](boost::filesystem::path, string) { return optional<string>(); };

	/* Nothing should be listening on port 1 */
	for (auto login: { "", "fred:secret@", "fred:sec/r@et@" }) {
		auto const error = get_from_url(string("ftp://") + login + "127.0.0.1:1/file", true, false, load);
		BOOST_REQUIRE(error);
		BOOST_CHECK(error->find("127.0.0.1:1/file") != string::npos);
		BOOST_CHECK(error->find("fred") == string::npos);
		BOOST_CHECK(error->find("sec") == string::npos);
	}
}


/** Check that a user name and password in a URL are not passed on after a download */
BOOST_AUTO_TEST_CASE(no_login_after_download_test)
{
	auto constexpr HTTP_PORT = 9143;

	/* This will give a 404 page, which is good enough as something to download */
	HTTPServer server(HTTP_PORT);
	boost::thread server_thread(boost::bind(&HTTPServer::run, &server));

	string loaded;
	auto load = [&loaded](boost::filesystem::path, string url) {
		loaded = url;
		return optional<string>();
	};

	auto const error = get_from_url(fmt::format("http://fred:secret@127.0.0.1:{}/file", HTTP_PORT), true, false, load);

	server.stop();
	server_thread.join();

	BOOST_CHECK(!error);
	BOOST_CHECK_EQUAL(loaded, fmt::format("http://127.0.0.1:{}/file", HTTP_PORT));
}
