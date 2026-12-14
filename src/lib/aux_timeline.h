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


#ifndef DCPOMATIC_AUX_TIMELINE_H
#define DCPOMATIC_AUX_TIMELINE_H

// The timeline of SMPTE ST 430-14 section 6.2 over DCP immersive audio track files (ST 429-18, frame-wrapped: Dolby
// Atmos and IAB, both with Data Essence Coding UL 060E2B34.04010105.0E090604.00000000). Timeline Edit Unit t falls in
// the segment that covers it; its Data Item is the raw KLV triplet of the frame as stored in the file, so encrypted files
// are served as they are (ST 430-14 6.6.2.3) with their Cryptographic Context Set, and no key is ever needed here.

#include "auxdata_server.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace dcpomatic {
namespace AuxTimeline {

// One reel of the show: frames [entryPoint, entryPoint + duration) of a track file.
struct Segment {
    std::string path;          // DCP immersive audio track file (ST 429-18)
    uint32_t entryPoint = 0;   // first frame of the file played
    uint32_t duration = 0;     // frames played; 0 = to the end of the file
};

// What Segments() reports for one segment once the timeline is open.
struct SegmentInfo {
    std::string path;
    uint32_t begin = 0;              // first Timeline Edit Unit Index
    uint32_t frames = 0;             // edit units played (duration 0 resolved)
    int32_t editRateNumerator = 0;   // from the descriptor
    int32_t editRateDenominator = 1;
    bool encrypted = false;
};

struct TimelineConfig {
    uint64_t maxBytesPerFetch = 32 * 1024 * 1024;  // stop early (6.6.1) once the items reach this size
};

class TrackFileTimeline : public MxfServer::AuxDataTimeline {
public:
    explicit TrackFileTimeline(TimelineConfig const &iConfig = TimelineConfig());
    ~TrackFileTimeline() override;

    // Opens every file (ASDCP::ATMOS::MXFReader, else ASDCP::DCData::MXFReader), reads descriptor, index and, if
    // encrypted, the Cryptographic Context Set. False and oError naming the segment on: a file that does not open as a
    // DCP immersive audio track file (Data Essence Coding of ST 429-18), entryPoint + duration beyond its frames,
    // nothing to play, an empty list, or a total over 2^32 - 1 edit units. On failure the timeline is left empty.
    bool Open(std::vector<Segment> const &iSegments, std::string &oError);

    uint32_t Duration() const;  // edit units of the whole timeline
    std::vector<SegmentInfo> Segments() const;  // in timeline order; empty before a successful Open

    bool Fetch(MxfServer::AuxDataRequest const &iRequest, MxfServer::TimelineSlice &oSlice,
               std::string &oError) override;

private:
    struct Track;  // one opened segment
    TimelineConfig config_;
    std::vector<std::unique_ptr<Track>> tracks_;
    uint32_t duration_ = 0;
    std::mutex mutex_;  // serialises the file reads of Fetch
};

} // namespace AuxTimeline
} // namespace dcpomatic

#endif
