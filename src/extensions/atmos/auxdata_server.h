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


#ifndef DCPOMATIC_MXF_SERVER_AUXDATA_SERVER_H
#define DCPOMATIC_MXF_SERVER_AUXDATA_SERVER_H

// The server side of the Aux Data transfer of SMPTE ST 430-14 section 6 (the Digital Cinema Server answering a
// Processor): the request in auxdata_request.h, the response of 6.6 built here, and the HTTP/1.1 server in http_server.h.
// The Data Items come from an AuxDataTimeline that the caller implements (6.2: the Data Items of the Aux Data Track Files
// and Immersive Audio Track Files that sit on the timeline of the show). Nothing here reads an MXF file.
//
// Message body (6.6.2.3): an AuxDataBlockTransferHeader pack (Table 10) and zero or more AuxDataBlock packs (Table 11),
// each a 16-byte key, a 5-byte long-form BER length (0x84 and 4 bytes) and the items of the table in order, big-endian.
// Items of a pack carry no key of their own (the ULs of the tables name them); Table 10 and 11 give their lengths.

#include "auxdata_request.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dcpomatic {
namespace MxfServer {

// One AuxDataBlock (Table 11): a Data Item of an Aux Data Track File on the timeline.
struct DataItem {
    uint32_t editUnitIndex = 0;       // Timeline Edit Unit Index
    int32_t editRateNumerator = 24;   // Edit Rate of the timeline Edit Unit, as an MXF Rational
    int32_t editRateDenominator = 1;
    UniversalLabel codingUL{};        // Data Essence Coding UL of the source Aux Data Track File
    std::vector<uint8_t> data;        // Source Data Item: the KLV triplets of the Data Item
    std::vector<uint8_t> cryptographicContext; // Cryptographic Context Set; empty when the KLV triplets are plaintext
};

// What the timeline gives for a request: the Data Items in timeline order, and how many Edit Units from start it
// considered (the "Edit Unit Range Count" of the header; at most the requested count; less when the timeline is shorter
// or the server stops early, in which case the Processor asks again from start + count).
struct TimelineSlice {
    uint32_t count = 0;
    std::vector<DataItem> items;
};

class AuxDataTimeline {
public:
    virtual ~AuxDataTimeline() {}

    // Fills oSlice for iRequest. Items have iRequest.codingUL (byte 7, the version byte, may differ), edit units in
    // [start, start + count), in order. An interval without Data Items is no error. When iRequest.acceptEncrypted is
    // false the items must be plaintext; when iRequest.acceptPlaintext is false they must be encrypted.
    // False and oError set on an internal error (answered 500).
    virtual bool Fetch(AuxDataRequest const &iRequest, TimelineSlice &oSlice, std::string &oError) = 0;

    // 6.6.3: true and the absolute URL when the Data Items of iCodingUL are served elsewhere (answered 301 Moved
    // Permanently, Location: oLocation).
    virtual bool MovedTo(UniversalLabel const &iCodingUL, std::string &oLocation)
    {
        (void)iCodingUL;
        (void)oLocation;
        return false;
    }

    // Another file served by GET at iPath (outside /v1/auxdata/editunits), such as the RPL of ST 430-11 that the Set RPL
    // Location of ST 430-10 points to: true with its content type and body, false for 404.
    virtual bool Resource(std::string const &iPath, std::string &oContentType, std::vector<uint8_t> &oBody)
    {
        (void)iPath;
        (void)oContentType;
        (void)oBody;
        return false;
    }
};

struct HttpResponse {
    int status = 200;
    std::string reason = "OK";
    std::string contentType;
    std::string location; // 301 only
    std::string allow;    // 405 only
    std::vector<uint8_t> body;
};

// The body of a 200 response (6.6.2.3). False and oError when a Data Item is outside the interval, out of order, or
// too long for the 5-byte BER length, or is encrypted though the request does not accept it.
bool EncodeTransferBody(AuxDataRequest const &iRequest, TimelineSlice const &iSlice, std::vector<uint8_t> &oBody,
                        std::string &oError);

// The whole answer to one HTTP request: iMethod and iTarget as in the request line (the request-target with its query,
// and a fragment if any, which is ignored: 6.5.2.4). 200 with application/smpte336m (6.6.2), 301 (6.6.3), 400 for a
// query that does not conform (6.6.4), 500 (6.6.5, text/plain). Any other method is 405 and any other path 404 (6.1 lets
// the server answer other requests as it likes).
HttpResponse HandleRequest(std::string const &iMethod, std::string const &iTarget, AuxDataTimeline &iTimeline);

} // namespace MxfServer
} // namespace dcpomatic

#endif // #ifndef DCPOMATIC_MXF_SERVER_AUXDATA_SERVER_H
