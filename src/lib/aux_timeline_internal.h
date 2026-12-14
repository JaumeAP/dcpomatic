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


#ifndef DCPOMATIC_AUX_TIMELINE_INTERNAL_H
#define DCPOMATIC_AUX_TIMELINE_INTERNAL_H

// Pieces of aux_timeline.cpp exposed for the selfcheck only.

#include <cstdint>
#include <string>
#include <vector>

namespace dcpomatic {
namespace AuxTimeline {
namespace Internal {

// Walks the KLV triplets of iHeader (16-byte key, BER length, value) from its start. True and oSet the whole triplet
// when exactly one has the Cryptographic Context Key of ST 429-6 (060e2b34 02530101 0d010401 02020000, byte 7 ignored);
// false when there is none, more than one, or a triplet runs past the end of iHeader.
// Walks the KLV triplets of iHeader from its start; true and oCount when they tile it exactly.
bool CountKlvs(std::vector<uint8_t> const &iHeader, uint64_t &oCount);

// Bytes [0, offset of the first frame) of a track file: the header partition and its metadata.
bool ReadHeaderBeforeFirstFrame(std::string const &iPath, std::vector<uint8_t> &oHeader);

bool FindCryptographicContext(std::vector<uint8_t> const &iHeader, std::vector<uint8_t> &oSet);

}  // namespace Internal
}  // namespace AuxTimeline
}  // namespace dcpomatic

#endif
