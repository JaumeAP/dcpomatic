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


#ifndef DCPOMATIC_ACS_MESSAGES_H
#define DCPOMATIC_ACS_MESSAGES_H

// The messages of the Auxiliary Content Synchronization Protocol (SMPTE ST 430-10:2010) that ST 430-14 Processors use,
// as Fixed Length Packs (6.1.2): a 16-byte key 06 0E 2B 34 02 05 01 01 02 07 02 xx yy 00 00 00 (Annex A), a long-form
// 4-byte BER length (0x83 and 3 bytes), then the items, big-endian (6.2). Inner lengths are 4-byte BER too. The Status
// Response (6.4) is plain items: a u8 key, a 4-byte BER text length, the UTF-8 text (absent when 0). No I/O here but
// ReadPack.

#include <cstdint>
#include <string>
#include <vector>

namespace dcpomatic {
namespace AcsProtocol {

enum class Kind : uint8_t {
    BadRequest,      // response only (7.1)
    Announce,        // 7.2.1
    GetNewLease,     // 7.2.2
    GetStatus,       // 7.2.3
    SetRplLocation,  // 7.2.4
    SetOutputMode,   // 7.2.5
    UpdateTimeline,  // 7.2.6
    TerminateLease,  // 7.2.7
};

// General Status Response Key (6.4.1); 11-255 reserved and kept as received.
enum class StatusKey : uint8_t {
    Successful = 0, Failed = 1, Invalid = 2, Busy = 3, LeaseTimeout = 4, PlayoutIdMismatch = 5, GeneralError = 6,
    RecoverableError = 7, RplError = 8, ResourceError = 9, Processing = 10,
};

struct Request {  // what the DCS sends
    Kind kind = Kind::GetStatus;
    uint32_t requestId = 0;
    int64_t currentTime = 0;        // Announce: seconds since the epoch
    std::string deviceDescription;  // Announce: runs to the end of the pack
    uint32_t leaseDuration = 0;     // GetNewLease: seconds
    uint32_t playoutId = 0;         // SetRplLocation, UpdateTimeline
    std::string resourceUrl;        // SetRplLocation: runs to the end of the pack
    bool outputEnabled = false;     // SetOutputMode
    uint64_t timelinePosition = 0;  // UpdateTimeline (Timeline Extension Count is always 0 here)
    uint64_t editRateNumerator = 0;
    uint64_t editRateDenominator = 1;
};

struct Response {  // what the DCS receives
    Kind kind = Kind::GetStatus;
    uint32_t requestId = 0;          // not in a Bad Request Response
    int64_t currentTime = 0;         // Announce
    std::string deviceDescription;   // Announce: BER4 length and text
    uint8_t status = 0;              // General Status Response Key, raw
    std::string statusText;
    std::vector<uint8_t> requestCopy;  // BadRequest
};

std::vector<uint8_t> EncodeRequest(Request const &iRequest);
std::vector<uint8_t> EncodeResponse(Response const &iResponse);  // for a fake ACS in tests

// From a whole pack (key, 4-byte BER, value). False and oError on an unknown key, a key of the other direction, a pack
// BER other than 0x83 and 3 bytes or disagreeing with the size, a value shorter than its items, an inner length past the
// end, or bytes left over.
bool DecodeResponse(std::vector<uint8_t> const &iPack, Response &oResponse, std::string &oError);
bool DecodeRequest(std::vector<uint8_t> const &iPack, Request &oRequest, std::string &oError);  // for a fake ACS

// Reads one pack from a socket: 16 + 4 bytes, then the value. iTimeoutMs bounds the whole pack. False on EOF, timeout,
// a socket error, or a pack BER other than 0x83.
bool ReadPack(int iSocket, int iTimeoutMs, std::vector<uint8_t> &oPack, std::string &oError);

} // namespace AcsProtocol
} // namespace dcpomatic

#endif
