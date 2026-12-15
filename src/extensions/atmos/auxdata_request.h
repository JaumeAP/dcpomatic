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


#ifndef DCPOMATIC_MXF_SERVER_AUXDATA_REQUEST_H
#define DCPOMATIC_MXF_SERVER_AUXDATA_REQUEST_H

// The request of SMPTE ST 430-14 section 6.5: GET /v1/auxdata/editunits?coding_UL=..&start=..&count=..&accept=..
// This file parses the query component (6.5.2.3, Tables 8 and 9). The parser does no I/O.

#include <array>
#include <cstdint>
#include <string>

namespace dcpomatic {
namespace MxfServer {

constexpr char const *kAuxDataPath = "/v1/auxdata/editunits"; // 6.5.2.2

using UniversalLabel = std::array<uint8_t, 16>;

struct AuxDataRequest {
    UniversalLabel codingUL{}; // Data Essence Coding UL of the Data Items asked for
    uint32_t start = 0;        // first Timeline Edit Unit Index
    uint32_t count = 0;        // number of Edit Units; the interval is [start, start + count), in 64 bits
    bool acceptPlaintext = false;
    bool acceptEncrypted = false;
};

// Parses the query component (the text after "?", without the fragment): NAME=VALUE pairs joined by "&".
// The four parameters of Table 8 must be present, once each; other names are ignored (6.5.2.3). coding_UL is the UL as
// ST 298 Annex B writes it ("urn:smpte:ul:" and 32 hex digits, dotted or not; the prefix is optional). start and count
// are base 10 in [0, 2^32 - 1]. accept is a comma list of kinds, at least one of "plaintext" and "encrypted", each at
// most once; other kinds are ignored. Percent-encoding is decoded. False and oError set when the query does not conform:
// the server answers 400 Bad Request (6.6.4).
bool ParseAuxDataQuery(std::string const &iQuery, AuxDataRequest &oRequest, std::string &oError);

// The UL as ST 298 Annex B writes it: "urn:smpte:ul:" and four groups of 8 hex digits, lower case.
std::string FormatUniversalLabel(UniversalLabel const &iLabel);

} // namespace MxfServer
} // namespace dcpomatic

#endif // #ifndef DCPOMATIC_MXF_SERVER_AUXDATA_REQUEST_H
