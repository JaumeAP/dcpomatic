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


/** @file  test/atmos_server_test.cc
 *  @brief Test AtmosServer against a fake cinema processor: the RPL, the Aux Data request and the ACS messages.
 */


#include "extensions/atmos/acs_messages.h"
#include "extensions/atmos/atmos_server.h"
#include "lib/content_factory.h"
#include "lib/film.h"
#include "test.h"
#include <dcp/cpl.h>
#include <dcp/dcp.h>
#include <dcp/reel.h>
#include <dcp/reel_atmos_asset.h>
#include <libcxml/cxml.h>
#include <boost/test/unit_test.hpp>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <functional>
#include <mutex>
#include <thread>


using std::shared_ptr;
using std::string;
using std::vector;
using namespace dcpomatic::AcsProtocol;


namespace {


int
connect_to(uint16_t port)
{
	auto s = ::socket(AF_INET, SOCK_STREAM, 0);
	sockaddr_in address{};
	address.sin_family = AF_INET;
	address.sin_port = htons(port);
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	BOOST_REQUIRE(s >= 0);
	BOOST_REQUIRE_EQUAL(::connect(s, reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
	return s;
}


struct HttpReply
{
	int status = 0;
	string headers;
	string body;
};


/** One GET to the server on this machine, read until the server closes */
HttpReply
get(uint16_t port, string target)
{
	auto s = connect_to(port);
	auto const request = "GET " + target + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
	BOOST_REQUIRE_EQUAL(::send(s, request.data(), request.size(), 0), static_cast<ssize_t>(request.size()));

	string all;
	char buffer[4096];
	ssize_t n;
	while ((n = ::recv(s, buffer, sizeof(buffer), 0)) > 0) {
		all.append(buffer, n);
	}
	::close(s);

	HttpReply reply;
	auto const end = all.find("\r\n\r\n");
	BOOST_REQUIRE(end != string::npos);
	reply.headers = all.substr(0, end);
	reply.body = all.substr(end + 4);
	reply.status = std::stoi(all.substr(all.find(' ') + 1, 3));
	return reply;
}


/** A cinema processor's ACS on this machine that answers every request RRP successful and logs them */
class FakeAcs
{
public:
	explicit FakeAcs(uint16_t port)
		: _socket(connect_to(port))
		, _thread([this]() { run(); })
	{}

	~FakeAcs()
	{
		::shutdown(_socket, SHUT_RDWR);
		_thread.join();
		::close(_socket);
	}

	/** @return the last request of this kind, waiting up to 5s for one that matches */
	boost::optional<Request> wait_for(Kind kind, std::function<bool (Request const&)> match = [](Request const&) { return true; })
	{
		for (int i = 0; i < 500; ++i) {
			{
				std::lock_guard<std::mutex> lm(_mutex);
				for (auto j = _log.rbegin(); j != _log.rend(); ++j) {
					if (j->kind == kind && match(*j)) {
						return *j;
					}
				}
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		return {};
	}

private:
	void run()
	{
		while (true) {
			vector<uint8_t> pack;
			string error;
			Request request;
			if (!ReadPack(_socket, 60000, pack, error) || !DecodeRequest(pack, request, error)) {
				break;
			}
			{
				std::lock_guard<std::mutex> lm(_mutex);
				_log.push_back(request);
			}
			Response response;
			response.kind = request.kind;
			response.requestId = request.requestId;
			if (request.kind == Kind::Announce) {
				response.deviceDescription = "Fake processor";
			}
			auto const out = EncodeResponse(response);
			if (::send(_socket, out.data(), out.size(), 0) != static_cast<ssize_t>(out.size())) {
				break;
			}
		}
	}

	int _socket;
	std::mutex _mutex;
	vector<Request> _log;
	std::thread _thread;
};


shared_ptr<dcp::CPL>
cpl_of(shared_ptr<Film> film)
{
	dcp::DCP dcp(film->dir(film->dcp_name()));
	dcp.read();
	BOOST_REQUIRE_EQUAL(dcp.cpls().size(), 1U);
	return dcp.cpls()[0];
}


}


BOOST_AUTO_TEST_CASE(atmos_server_test)
{
	auto film = new_test_film("atmos_server_test", content_factory("test/data/atmos_0.mxf"));
	make_and_verify_dcp(film, { dcp::VerificationNote::Code::MISSING_CPL_METADATA });
	auto cpl = cpl_of(film);
	auto atmos = cpl->reels()[0]->atmos();
	BOOST_REQUIRE(atmos);

	AtmosServer server;
	BOOST_REQUIRE_EQUAL(server.start("127.0.0.1", 0, 0), "");

	/* Nothing to fetch before a show is loaded */
	BOOST_CHECK_EQUAL(get(server.http_port(), "/rpl.xml").status, 404);

	BOOST_REQUIRE_EQUAL(server.load(cpl), "");

	/* The RPL (ST 430-11) */
	auto rpl_reply = get(server.http_port(), "/rpl.xml");
	BOOST_REQUIRE_EQUAL(rpl_reply.status, 200);
	BOOST_CHECK_EQUAL(rpl_reply.body, server.rpl());
	cxml::Document rpl("ResourcePresentationList");
	rpl.read_string(rpl_reply.body);
	auto const playout_id = rpl.number_attribute<uint32_t>("PlayoutID");
	auto reel_resources = rpl.node_children("ReelResources");
	BOOST_REQUIRE_EQUAL(reel_resources.size(), cpl->reels().size());
	BOOST_CHECK_EQUAL(reel_resources[0]->string_attribute("ReelID"), "urn:uuid:" + cpl->reels()[0]->id());
	BOOST_CHECK_EQUAL(reel_resources[0]->string_attribute("TimelineOffset"), "0");
	BOOST_CHECK_EQUAL(reel_resources[0]->string_attribute("EditRate"), fmt::format("{} {}", atmos->edit_rate().numerator, atmos->edit_rate().denominator));
	auto resource = reel_resources[0]->node_child("ReelResource");
	BOOST_CHECK_EQUAL(resource->string_attribute("Id"), "urn:uuid:" + atmos->id());
	BOOST_CHECK_EQUAL(resource->string_attribute("ResourceType"), "AuxData");
	BOOST_CHECK_EQUAL(resource->number_attribute<int64_t>("IntrinsicDuration"), atmos->intrinsic_duration());
	BOOST_CHECK_EQUAL(resource->number_attribute<int64_t>("Duration"), atmos->actual_duration());

	/* A request of ST 430-14 6.5 for the first frame; DCP-o-matic writes the Atmos in the clear */
	auto frames = get(
		server.http_port(),
		"/v1/auxdata/editunits?coding_UL=urn:smpte:ul:060e2b34.04010105.0e090604.00000000&start=0&count=1&accept=plaintext"
		);
	BOOST_CHECK_EQUAL(frames.status, 200);
	BOOST_CHECK(frames.headers.find("application/smpte336m") != string::npos);
	BOOST_CHECK(!frames.body.empty());

	/* A processor that connects is given the show, then where it is and that it plays */
	FakeAcs acs(server.acs_port());
	auto const url = fmt::format("http://127.0.0.1:{}/rpl.xml", server.http_port());
	auto set_rpl = acs.wait_for(Kind::SetRplLocation);
	BOOST_REQUIRE(set_rpl);
	BOOST_CHECK_EQUAL(set_rpl->resourceUrl, url);
	BOOST_CHECK_EQUAL(set_rpl->playoutId, playout_id);

	server.update_timeline(5);
	server.set_output(true);
	auto update = acs.wait_for(Kind::UpdateTimeline, [](Request const& r) { return r.timelinePosition == 5; });
	BOOST_REQUIRE(update);
	BOOST_CHECK_EQUAL(update->playoutId, playout_id);
	BOOST_CHECK_EQUAL(update->editRateNumerator, static_cast<uint64_t>(atmos->edit_rate().numerator));
	BOOST_CHECK_EQUAL(update->editRateDenominator, static_cast<uint64_t>(atmos->edit_rate().denominator));
	BOOST_CHECK(acs.wait_for(Kind::SetOutputMode, [](Request const& r) { return r.outputEnabled; }));
}


/** A DCP without Atmos is refused, and the show already served stays */
BOOST_AUTO_TEST_CASE(atmos_server_no_atmos_test)
{
	auto atmos_film = new_test_film("atmos_server_no_atmos_test_atmos", content_factory("test/data/atmos_0.mxf"));
	make_and_verify_dcp(atmos_film, { dcp::VerificationNote::Code::MISSING_CPL_METADATA });
	auto picture_film = new_test_film("atmos_server_no_atmos_test_picture", content_factory("test/data/flat_red.png"));
	make_and_verify_dcp(picture_film);

	AtmosServer server;
	BOOST_REQUIRE_EQUAL(server.start("127.0.0.1", 0, 0), "");
	BOOST_REQUIRE_EQUAL(server.load(cpl_of(atmos_film)), "");
	auto const rpl = server.rpl();

	BOOST_CHECK_EQUAL(server.load(cpl_of(picture_film)), "Some reels of this DCP have no Atmos");
	BOOST_CHECK_EQUAL(server.rpl(), rpl);
	BOOST_CHECK_EQUAL(get(server.http_port(), "/rpl.xml").status, 200);
}
