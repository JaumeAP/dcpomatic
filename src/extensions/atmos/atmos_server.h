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


#ifndef DCPOMATIC_ATMOS_SERVER_H
#define DCPOMATIC_ATMOS_SERVER_H


#include <dcp/types.h>
#include <cstdint>
#include <memory>
#include <string>


namespace dcp {
	class CPL;
}

namespace dcpomatic {
	namespace AcsProtocol {
		class DcsServer;
	}
	namespace MxfServer {
		class HttpServer;
	}
}


/** The Digital Cinema Server side of the immersive audio link to a cinema processor (a Dolby CP850 or CP950, say):
 *  the processor connects with the Auxiliary Content Synchronization Protocol of SMPTE ST 430-10, is told where the
 *  Resource Presentation List (ST 430-11) is and where the show is, and fetches the Atmos frames of the DCP over HTTP
 *  as SMPTE ST 430-14 section 6 specifies.  The frames are served as they are stored, so encrypted ones stay
 *  encrypted (the processor needs its own KDM).  The synchronization signal is not made here: it is the FSK on
 *  channel 14 of the DCP's sound, which must reach the processor unaltered.
 */
class AtmosServer
{
public:
	AtmosServer();
	~AtmosServer();

	AtmosServer(AtmosServer const&) = delete;
	AtmosServer& operator=(AtmosServer const&) = delete;

	/** Listen for processors on acs_port (ST 430-10 says 4170) and for their requests on http_port, on every
	 *  interface.  advertised_host is the address the processors reach this machine at; it goes in the Resource URL.
	 *  @return empty on success, otherwise what went wrong (nothing is left running then).
	 */
	std::string start(std::string advertised_host, uint16_t acs_port, uint16_t http_port);
	void stop();

	uint16_t acs_port() const;
	uint16_t http_port() const;

	/** Serve the Atmos of cpl, whose assets must be resolved, and announce it to every processor.
	 *  @return empty on success, otherwise why not (nothing is served then).
	 */
	std::string load(std::shared_ptr<const dcp::CPL> cpl);

	/** Tell every processor where the show is, in edit units of the CPL from its start */
	void update_timeline(int64_t position);
	/** Tell every processor to play its output (once the show has a position) or not */
	void set_output(bool enabled);

	/** @return the Resource Presentation List of the loaded show, empty with none */
	std::string rpl() const;

private:
	class Timeline;

	std::unique_ptr<Timeline> _timeline;
	std::unique_ptr<dcpomatic::MxfServer::HttpServer> _http;
	std::unique_ptr<dcpomatic::AcsProtocol::DcsServer> _dcs;
	std::string _advertised_host;
	dcp::Fraction _edit_rate;
	uint32_t _playout_id = 0;
};


#endif
