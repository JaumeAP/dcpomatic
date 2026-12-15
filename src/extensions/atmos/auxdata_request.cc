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


#include "auxdata_request.h"

#include <cctype>
#include <cstdio>
#include <map>
#include <vector>

namespace dcpomatic {
namespace MxfServer {

namespace {

int HexValue(char iChar)
{
    if (iChar >= '0' && iChar <= '9')
    {
        return iChar - '0';
    }
    if (iChar >= 'a' && iChar <= 'f')
    {
        return iChar - 'a' + 10;
    }
    if (iChar >= 'A' && iChar <= 'F')
    {
        return iChar - 'A' + 10;
    }
    return -1;
}

// PCT-ENCODED = "%" HEXDIG HEXDIG. "+" is not a space here: VALUE has no space and "+" is one of its DELIMS.
bool PercentDecode(std::string const &iText, std::string &oDecoded)
{
    oDecoded.clear();
    for (std::size_t i = 0; i < iText.size(); ++i)
    {
        if (iText[i] != '%')
        {
            oDecoded.push_back(iText[i]);
            continue;
        }
        if (i + 2 >= iText.size())
        {
            return false;
        }
        int const high = HexValue(iText[i + 1]);
        int const low = HexValue(iText[i + 2]);
        if (high < 0 || low < 0)
        {
            return false;
        }
        oDecoded.push_back(static_cast<char>(high * 16 + low));
        i += 2;
    }
    return true;
}

bool ParseUniversalLabel(std::string const &iText, UniversalLabel &oLabel)
{
    std::string text = iText;
    std::string const prefix = "urn:smpte:ul:";
    if (text.compare(0, prefix.size(), prefix) == 0)
    {
        text = text.substr(prefix.size());
    }
    std::vector<int> digits;
    for (char c : text)
    {
        if (c == '.')
        {
            continue;
        }
        int const v = HexValue(c);
        if (v < 0)
        {
            return false;
        }
        digits.push_back(v);
    }
    if (digits.size() != 32)
    {
        return false;
    }
    for (std::size_t i = 0; i < 16; ++i)
    {
        oLabel[i] = static_cast<uint8_t>(digits[2 * i] * 16 + digits[2 * i + 1]);
    }
    return true;
}

// 1*DIGIT in [0, 2^32 - 1].
bool ParseUInt32(std::string const &iText, uint32_t &oValue)
{
    if (iText.empty())
    {
        return false;
    }
    uint64_t value = 0;
    for (char c : iText)
    {
        if (c < '0' || c > '9')
        {
            return false;
        }
        value = value * 10 + static_cast<uint64_t>(c - '0');
        if (value > 0xFFFFFFFFull)
        {
            return false;
        }
    }
    oValue = static_cast<uint32_t>(value);
    return true;
}

bool IsName(std::string const &iName)
{
    if (iName.empty())
    {
        return false;
    }
    for (char c : iName)
    {
        // NAME = 1*ALPHA, but the name coding_UL of Table 8 has an underscore.
        if (!std::isalpha(static_cast<unsigned char>(c)) && c != '_')
        {
            return false;
        }
    }
    return true;
}

} // namespace

bool ParseAuxDataQuery(std::string const &iQuery, AuxDataRequest &oRequest, std::string &oError)
{
    std::map<std::string, std::string> parameters;
    std::size_t position = 0;
    while (position <= iQuery.size())
    {
        std::size_t end = iQuery.find('&', position);
        if (end == std::string::npos)
        {
            end = iQuery.size();
        }
        std::string const pair = iQuery.substr(position, end - position);
        std::size_t const equals = pair.find('=');
        if (equals == std::string::npos || !IsName(pair.substr(0, equals)))
        {
            oError = "query parameter \"" + pair + "\" is not NAME=VALUE";
            return false;
        }
        std::string name = pair.substr(0, equals);
        std::string value;
        if (!PercentDecode(pair.substr(equals + 1), value))
        {
            oError = "bad percent-encoding in parameter " + name;
            return false;
        }
        if (!parameters.insert({name, value}).second)
        {
            oError = "parameter " + name + " appears twice";
            return false;
        }
        position = end + 1;
    }

    for (char const *required : {"coding_UL", "start", "count", "accept"})
    {
        if (parameters.find(required) == parameters.end())
        {
            oError = std::string("parameter ") + required + " is missing";
            return false;
        }
    }
    AuxDataRequest request;
    if (!ParseUniversalLabel(parameters["coding_UL"], request.codingUL))
    {
        oError = "coding_UL is not a UL: " + parameters["coding_UL"];
        return false;
    }
    if (!ParseUInt32(parameters["start"], request.start))
    {
        oError = "start is not an integer in [0, 2^32 - 1]: " + parameters["start"];
        return false;
    }
    if (!ParseUInt32(parameters["count"], request.count))
    {
        oError = "count is not an integer in [0, 2^32 - 1]: " + parameters["count"];
        return false;
    }

    std::string const &accept = parameters["accept"];
    std::map<std::string, int> kinds;
    position = 0;
    while (position <= accept.size())
    {
        std::size_t end = accept.find(',', position);
        if (end == std::string::npos)
        {
            end = accept.size();
        }
        std::string const kind = accept.substr(position, end - position);
        bool alpha = !kind.empty();
        for (char c : kind)
        {
            alpha = alpha && std::isalpha(static_cast<unsigned char>(c));
        }
        if (!alpha)
        {
            oError = "accept has a kind that is not 1*ALPHA";
            return false;
        }
        if (++kinds[kind] > 1)
        {
            oError = "accept has the kind " + kind + " twice";
            return false;
        }
        position = end + 1;
    }
    request.acceptPlaintext = kinds.count("plaintext") != 0;
    request.acceptEncrypted = kinds.count("encrypted") != 0;
    if (!request.acceptPlaintext && !request.acceptEncrypted)
    {
        oError = "accept has neither plaintext nor encrypted";
        return false;
    }
    oRequest = request;
    return true;
}

std::string FormatUniversalLabel(UniversalLabel const &iLabel)
{
    char text[64];
    std::snprintf(text, sizeof text, "urn:smpte:ul:%02x%02x%02x%02x.%02x%02x%02x%02x.%02x%02x%02x%02x.%02x%02x%02x%02x",
                  iLabel[0], iLabel[1], iLabel[2], iLabel[3], iLabel[4], iLabel[5], iLabel[6], iLabel[7], iLabel[8],
                  iLabel[9], iLabel[10], iLabel[11], iLabel[12], iLabel[13], iLabel[14], iLabel[15]);
    return text;
}

} // namespace MxfServer
} // namespace dcpomatic
