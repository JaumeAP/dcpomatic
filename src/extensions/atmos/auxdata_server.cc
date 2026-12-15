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


#include "auxdata_server.h"

namespace dcpomatic {
namespace MxfServer {

namespace {

// Table 10 and Table 11 pack keys.
constexpr uint8_t kHeaderKey[16] = {0x06, 0x0E, 0x2B, 0x34, 0x02, 0x7F, 0x01, 0x01,
                                    0x0C, 0x03, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t kBlockKey[16] = {0x06, 0x0E, 0x2B, 0x34, 0x02, 0x7F, 0x01, 0x01,
                                   0x0C, 0x03, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00};

void PutU32(std::vector<uint8_t> &oBytes, uint32_t iValue)
{
    for (int shift = 24; shift >= 0; shift -= 8)
    {
        oBytes.push_back(static_cast<uint8_t>(iValue >> shift));
    }
}

void PutU64(std::vector<uint8_t> &oBytes, uint64_t iValue)
{
    for (int shift = 56; shift >= 0; shift -= 8)
    {
        oBytes.push_back(static_cast<uint8_t>(iValue >> shift));
    }
}

// Long-form BER, fixed at 5 bytes (Tables 10 and 11).
void PutBer5(std::vector<uint8_t> &oBytes, uint32_t iLength)
{
    oBytes.push_back(0x84);
    PutU32(oBytes, iLength);
}

HttpResponse Text(int iStatus, char const *iReason, std::string const &iText)
{
    HttpResponse response;
    response.status = iStatus;
    response.reason = iReason;
    response.contentType = "text/plain";
    response.body.assign(iText.begin(), iText.end());
    return response;
}

} // namespace

bool EncodeTransferBody(AuxDataRequest const &iRequest, TimelineSlice const &iSlice, std::vector<uint8_t> &oBody,
                        std::string &oError)
{
    if (iSlice.count > iRequest.count)
    {
        oError = "the timeline covered " + std::to_string(iSlice.count) + " edit units for a request of " +
                 std::to_string(iRequest.count);
        return false;
    }
    std::vector<uint8_t> body;
    body.insert(body.end(), kHeaderKey, kHeaderKey + 16);
    PutBer5(body, 8);
    PutU32(body, iRequest.start); // Edit Unit Range Start Index: the start parameter
    PutU32(body, iSlice.count);   // Edit Unit Range Count

    uint64_t const end = static_cast<uint64_t>(iRequest.start) + iSlice.count;
    uint64_t previous = iRequest.start;
    for (DataItem const &item : iSlice.items)
    {
        if (item.editUnitIndex < iRequest.start || item.editUnitIndex >= end)
        {
            oError = "a Data Item at edit unit " + std::to_string(item.editUnitIndex) + " is outside [" +
                     std::to_string(iRequest.start) + ", " + std::to_string(end) + ")";
            return false;
        }
        if (item.editUnitIndex < previous)
        {
            oError = "the Data Items are not in timeline order";
            return false;
        }
        previous = item.editUnitIndex;
        bool sameCoding = true; // byte 7 (the version byte) is ignored, as the timeline matches it
        for (std::size_t i = 0; i < item.codingUL.size(); ++i)
        {
            if (i != 7 && item.codingUL[i] != iRequest.codingUL[i])
            {
                sameCoding = false;
            }
        }
        if (!sameCoding)
        {
            oError = "a Data Item has another Data Essence Coding UL than the request";
            return false;
        }
        if (!item.cryptographicContext.empty() && !iRequest.acceptEncrypted)
        {
            oError = "an encrypted Data Item for a request that does not accept encrypted";
            return false;
        }
        if (item.cryptographicContext.empty() && !iRequest.acceptPlaintext) // 6.6.2.3: encrypted only
        {
            oError = "a plaintext Data Item for a request that does not accept plaintext";
            return false;
        }
        uint64_t const length = 4 + 8 + 16 + 8 + item.data.size() + 8 + item.cryptographicContext.size();
        if (length > 0xFFFFFFFFull)
        {
            oError = "a Data Item is too long for the 5-byte BER length of the AuxDataBlock";
            return false;
        }
        body.insert(body.end(), kBlockKey, kBlockKey + 16);
        PutBer5(body, static_cast<uint32_t>(length));
        PutU32(body, item.editUnitIndex);
        PutU32(body, static_cast<uint32_t>(item.editRateNumerator));
        PutU32(body, static_cast<uint32_t>(item.editRateDenominator));
        body.insert(body.end(), item.codingUL.begin(), item.codingUL.end());
        PutU64(body, item.data.size());
        body.insert(body.end(), item.data.begin(), item.data.end());
        PutU64(body, item.cryptographicContext.size());
        body.insert(body.end(), item.cryptographicContext.begin(), item.cryptographicContext.end());
    }
    oBody.swap(body);
    return true;
}

HttpResponse HandleRequest(std::string const &iMethod, std::string const &iTarget, AuxDataTimeline &iTimeline)
{
    std::string target = iTarget.substr(0, iTarget.find('#')); // the fragment is ignored
    std::size_t const question = target.find('?');
    std::string const path = target.substr(0, question);
    if (path != kAuxDataPath)
    {
        HttpResponse other;
        if (iMethod == "GET" && iTimeline.Resource(path, other.contentType, other.body))
        {
            return other;
        }
        return Text(404, "Not Found", "not found: " + path + "\n");
    }
    if (iMethod != "GET")
    {
        HttpResponse response = Text(405, "Method Not Allowed", "only GET\n");
        response.allow = "GET";
        return response;
    }
    AuxDataRequest request;
    std::string error;
    if (question == std::string::npos || !ParseAuxDataQuery(target.substr(question + 1), request, error))
    {
        return Text(400, "Bad Request", (question == std::string::npos ? "no query component" : error) + "\n");
    }

    std::string location;
    if (iTimeline.MovedTo(request.codingUL, location))
    {
        HttpResponse response = Text(301, "Moved Permanently", "moved to " + location + "\n");
        response.location = location;
        return response;
    }
    TimelineSlice slice;
    std::vector<uint8_t> body;
    if (!iTimeline.Fetch(request, slice, error) || !EncodeTransferBody(request, slice, body, error))
    {
        return Text(500, "Internal Server Error", error + "\n");
    }
    HttpResponse response;
    response.contentType = "application/smpte336m";
    response.body.swap(body);
    return response;
}

} // namespace MxfServer
} // namespace dcpomatic
