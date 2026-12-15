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


#include "aux_timeline.h"
#include "aux_timeline_internal.h"

#include <asdcp/AS_DCP.h>
#include <asdcp/KM_fileio.h>
#include <asdcp/KM_util.h>

#include <algorithm>
#include <cstring>

namespace dcpomatic {
namespace AuxTimeline {

struct TrackFileTimeline::Track {
    std::string path;
    uint32_t begin = 0;                  // first Timeline Edit Unit Index of the segment
    std::vector<uint64_t> offsets;       // absolute file offset of the triplet of each frame played
    int32_t editRateNumerator = 0;
    int32_t editRateDenominator = 1;
    MxfServer::UniversalLabel codingUL{};
    bool encrypted = false;
    std::vector<uint8_t> cryptographicContext;  // raw KLV set, encrypted files only
    uint64_t fileSize = 0;
    Kumu::FileReader file;
};

namespace {

struct OpenedFile {
    ASDCP::DCData::DCDataDescriptor descriptor{};
    bool encrypted = false;
    std::vector<uint64_t> offsets;
};

// Reads descriptor, encryption flag and the offsets of frames [entry, entry + count) with reader type R.
template <typename R>
bool ReadIndex(R &reader, uint32_t iEntry, uint32_t iCount, OpenedFile &oFile)
{
    ASDCP::WriterInfo info;
    if (ASDCP_FAILURE(reader.FillWriterInfo(info))) return false;
    oFile.encrypted = info.EncryptedEssence;
    oFile.offsets.clear();
    oFile.offsets.reserve(iCount);
    for (uint32_t k = 0; k < iCount; ++k) {
        Kumu::fpos_t offset = 0;
        i8_t temporal = 0, key = 0;
        if (ASDCP_FAILURE(reader.LocateFrame(iEntry + k, offset, temporal, key))) return false;
        oFile.offsets.push_back(static_cast<uint64_t>(offset));
    }
    return true;
}

// True for the key of a frame: the frame-wrapped Immersive Audio Data Element of ST 429-18 6.1
// (060e2b34 01020105 0e090601 000000nn, any stream number nn) or the Encrypted Triplet of ST 429-6
// (060e2b34 02040101 0d010301 027e0100); byte 7, the version byte, ignored in both.
bool IsFrameKey(uint8_t const *iKey)
{
    static const uint8_t kElement[15] = {0x06, 0x0e, 0x2b, 0x34, 0x01, 0x02, 0x01, 0x05,
                                         0x0e, 0x09, 0x06, 0x01, 0x00, 0x00, 0x00};
    static const uint8_t kEncrypted[16] = {0x06, 0x0e, 0x2b, 0x34, 0x02, 0x04, 0x01, 0x01,
                                           0x0d, 0x01, 0x03, 0x01, 0x02, 0x7e, 0x01, 0x00};
    bool element = true, encrypted = true;
    for (size_t i = 0; i < 16; ++i) {
        if (i == 7) continue;
        if (i < 15 && iKey[i] != kElement[i]) element = false;
        if (iKey[i] != kEncrypted[i]) encrypted = false;
    }
    return element || encrypted;
}

// UL equality ignoring byte index 7, the version byte (ST 298).
bool SameLabel(MxfServer::UniversalLabel const &iA, MxfServer::UniversalLabel const &iB)
{
    for (size_t i = 0; i < 16; ++i) {
        if (i != 7 && iA[i] != iB[i]) return false;
    }
    return true;
}

// Reads bytes [0, iEnd) of iPath.
bool ReadHead(std::string const &iPath, uint64_t iEnd, std::vector<uint8_t> &oBytes)
{
    Kumu::FileReader reader;
    if (ASDCP_FAILURE(reader.OpenRead(iPath)) || iEnd > 0xFFFFFFFFull) return false;
    oBytes.resize(static_cast<size_t>(iEnd));
    ui32_t got = 0;
    return ASDCP_SUCCESS(reader.Read(oBytes.data(), static_cast<ui32_t>(iEnd), &got)) && got == iEnd;
}

} // namespace

namespace Internal {

namespace {

// Calls iVisit(key, whole triplet, size) for each KLV triplet of iHeader. False when one runs past the end.
template <typename F>
bool WalkKlvs(std::vector<uint8_t> const &iHeader, F iVisit)
{
    size_t pos = 0;
    size_t const size = iHeader.size();
    while (pos < size) {
        if (size - pos < 17) return false;
        uint8_t const *k = iHeader.data() + pos;
        uint8_t const first = k[16];
        uint64_t length = first;
        size_t ber = 1;
        if (first & 0x80) {
            ber = 1 + (first & 0x7F);
            if (ber > 9 || size - pos < 16 + ber) return false;
            length = 0;
            for (size_t i = 1; i < ber; ++i) length = (length << 8) | k[16 + i];
        }
        if (length > size - pos - 16 - ber) return false;
        size_t const total = 16 + ber + static_cast<size_t>(length);
        if (!iVisit(k, total)) return false;
        pos += total;
    }
    return true;
}

} // namespace

bool CountKlvs(std::vector<uint8_t> const &iHeader, uint64_t &oCount)
{
    oCount = 0;
    return WalkKlvs(iHeader, [&oCount](uint8_t const *, size_t) { ++oCount; return true; });
}

bool ReadHeaderBeforeFirstFrame(std::string const &iPath, std::vector<uint8_t> &oHeader)
{
    Kumu::FileReaderFactory factory;
    Kumu::fpos_t offset = 0;
    i8_t temporal = 0, key = 0;
    bool located = false;
    {
        ASDCP::ATMOS::MXFReader reader(factory);
        located = ASDCP_SUCCESS(reader.OpenRead(iPath)) && ASDCP_SUCCESS(reader.LocateFrame(0, offset, temporal, key));
    }
    if (!located) {
        ASDCP::DCData::MXFReader reader(factory);
        located = ASDCP_SUCCESS(reader.OpenRead(iPath)) && ASDCP_SUCCESS(reader.LocateFrame(0, offset, temporal, key));
    }
    return located && ReadHead(iPath, static_cast<uint64_t>(offset), oHeader);
}

bool FindCryptographicContext(std::vector<uint8_t> const &iHeader, std::vector<uint8_t> &oSet)
{
    static const uint8_t kKey[16] = {0x06, 0x0e, 0x2b, 0x34, 0x02, 0x53, 0x01, 0x01,
                                     0x0d, 0x01, 0x04, 0x01, 0x02, 0x02, 0x00, 0x00};
    size_t found = 0;
    bool const tiled = WalkKlvs(iHeader, [&](uint8_t const *k, size_t total) {
        for (size_t i = 0; i < 16; ++i) {
            if (i != 7 && k[i] != kKey[i]) return true;
        }
        if (++found > 1) return false;
        oSet.assign(k, k + total);
        return true;
    });
    return tiled && found == 1;
}

} // namespace Internal

TrackFileTimeline::TrackFileTimeline(TimelineConfig const &iConfig) : config_(iConfig) {}

TrackFileTimeline::~TrackFileTimeline() = default;

uint32_t TrackFileTimeline::Duration() const { return duration_; }

std::vector<SegmentInfo> TrackFileTimeline::Segments() const
{
    std::vector<SegmentInfo> out;
    for (auto const &t : tracks_) {
        SegmentInfo s;
        s.path = t->path;
        s.begin = t->begin;
        s.frames = static_cast<uint32_t>(t->offsets.size());
        s.editRateNumerator = t->editRateNumerator;
        s.editRateDenominator = t->editRateDenominator;
        s.encrypted = t->encrypted;
        out.push_back(s);
    }
    return out;
}

bool TrackFileTimeline::Open(std::vector<Segment> const &iSegments, std::string &oError)
{
    tracks_.clear();
    duration_ = 0;
    if (iSegments.empty()) {
        oError = "no segment";
        return false;
    }
    std::vector<std::unique_ptr<Track>> tracks;
    uint64_t total = 0;
    Kumu::FileReaderFactory factory;
    for (size_t i = 0; i < iSegments.size(); ++i) {
        Segment const &segment = iSegments[i];
        std::string const where = "segment " + std::to_string(i) + " (" + segment.path + ")";
        ASDCP::DCData::DCDataDescriptor descriptor{};
        bool atmos = false;
        {
            ASDCP::ATMOS::MXFReader reader(factory);
            ASDCP::ATMOS::AtmosDescriptor atmosDescriptor;
            if (ASDCP_SUCCESS(reader.OpenRead(segment.path)) && ASDCP_SUCCESS(reader.FillAtmosDescriptor(atmosDescriptor))) {
                descriptor = atmosDescriptor;
                atmos = true;
            }
        }
        bool opened = atmos;
        if (!opened) {
            ASDCP::DCData::MXFReader reader(factory);
            opened = ASDCP_SUCCESS(reader.OpenRead(segment.path)) && ASDCP_SUCCESS(reader.FillDCDataDescriptor(descriptor));
        }
        if (!opened) {
            oError = where + ": does not open as a DCP immersive audio track file";
            return false;
        }
        // The DCData reader also opens ST 429-14 Aux Data track files: only ST 429-18's coding is served here.
        MxfServer::UniversalLabel coding{};
        std::copy(descriptor.DataEssenceCoding, descriptor.DataEssenceCoding + 16, coding.begin());
        static const MxfServer::UniversalLabel kImmersiveAudioCoding = {0x06, 0x0e, 0x2b, 0x34, 0x04, 0x01, 0x01, 0x05,
                                                                        0x0e, 0x09, 0x06, 0x04, 0x00, 0x00, 0x00, 0x00};
        if (!SameLabel(coding, kImmersiveAudioCoding)) {
            oError = where + ": its Data Essence Coding is not Immersive Audio Coding (ST 429-18 table 4)";
            return false;
        }
        uint32_t const frames = descriptor.ContainerDuration;
        if (segment.entryPoint >= frames) {
            oError = where + ": entry point " + std::to_string(segment.entryPoint) + " is not before its " +
                     std::to_string(frames) + " frames";
            return false;
        }
        uint32_t const duration = segment.duration == 0 ? frames - segment.entryPoint : segment.duration;
        if (static_cast<uint64_t>(segment.entryPoint) + duration > frames) {
            oError = where + ": entry point " + std::to_string(segment.entryPoint) + " + duration " +
                     std::to_string(duration) + " is beyond its " + std::to_string(frames) + " frames";
            return false;
        }
        OpenedFile file;
        bool indexed = false;
        if (atmos) {
            ASDCP::ATMOS::MXFReader reader(factory);
            indexed = ASDCP_SUCCESS(reader.OpenRead(segment.path)) && ReadIndex(reader, segment.entryPoint, duration, file);
        } else {
            ASDCP::DCData::MXFReader reader(factory);
            indexed = ASDCP_SUCCESS(reader.OpenRead(segment.path)) && ReadIndex(reader, segment.entryPoint, duration, file);
        }
        if (!indexed) {
            oError = where + ": cannot read its index";
            return false;
        }
        std::unique_ptr<Track> track(new Track);
        track->path = segment.path;
        track->begin = static_cast<uint32_t>(total);
        track->offsets = file.offsets;
        track->editRateNumerator = descriptor.EditRate.Numerator;
        track->editRateDenominator = descriptor.EditRate.Denominator;
        std::copy(descriptor.DataEssenceCoding, descriptor.DataEssenceCoding + 16, track->codingUL.begin());
        track->encrypted = file.encrypted;
        if (track->encrypted) {
            // The header partition and its metadata lie before the first frame: walk them for the context set.
            std::vector<uint8_t> head;
            if (!Internal::ReadHeaderBeforeFirstFrame(segment.path, head) ||
                !Internal::FindCryptographicContext(head, track->cryptographicContext)) {
                oError = where + ": encrypted, but no single Cryptographic Context set in its header";
                return false;
            }
        }
        if (ASDCP_FAILURE(track->file.OpenRead(segment.path))) {
            oError = where + ": cannot open for reading";
            return false;
        }
        track->fileSize = static_cast<uint64_t>(Kumu::FileSize(segment.path));
        total += duration;
        if (total > 0xFFFFFFFFull) {
            oError = where + ": the timeline passes 2^32 - 1 edit units";
            return false;
        }
        tracks.push_back(std::move(track));
    }
    tracks_ = std::move(tracks);
    duration_ = static_cast<uint32_t>(total);
    return true;
}

bool TrackFileTimeline::Fetch(MxfServer::AuxDataRequest const &iRequest, MxfServer::TimelineSlice &oSlice,
                              std::string &oError)
{
    oSlice.count = 0;
    oSlice.items.clear();
    if (iRequest.start >= duration_) return true;
    uint64_t const end = std::min<uint64_t>(static_cast<uint64_t>(iRequest.start) + iRequest.count, duration_);
    uint64_t bytes = 0;  // of the items taken so far
    for (uint64_t t = iRequest.start; t < end; ++t) {
        // The segment that covers t: the last one whose begin is <= t.
        auto it = std::upper_bound(tracks_.begin(), tracks_.end(), t,
                                   [](uint64_t v, std::unique_ptr<Track> const &tr) { return v < tr->begin; });
        Track &track = **(it - 1);
        if (!SameLabel(track.codingUL, iRequest.codingUL)) continue;
        std::string const where = "edit unit " + std::to_string(t) + " (" + track.path + ")";
        if (track.encrypted ? !iRequest.acceptEncrypted : !iRequest.acceptPlaintext) {
            if (!oSlice.items.empty()) {  // 6.6.1: send what is held, the Processor asks again from here
                oSlice.count = static_cast<uint32_t>(t - iRequest.start);
                return true;
            }
            oError = where + (track.encrypted ? ": the track file is encrypted and the request does not accept encrypted"
                                              : ": the track file is plaintext and the request does not accept plaintext");
            return false;
        }
        uint64_t const offset = track.offsets[static_cast<size_t>(t - track.begin)];
        MxfServer::DataItem item;
        item.editUnitIndex = static_cast<uint32_t>(t);
        item.editRateNumerator = track.editRateNumerator;
        item.editRateDenominator = track.editRateDenominator;
        item.codingUL = track.codingUL;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            std::string const at = where + ": bad triplet at offset " + std::to_string(offset);
            byte_t head[16 + 9];
            ui32_t got = 0;
            if (offset + sizeof head > track.fileSize || ASDCP_FAILURE(track.file.Seek(static_cast<Kumu::fpos_t>(offset))) ||
                ASDCP_FAILURE(track.file.Read(head, sizeof head, &got)) || got != sizeof head) {
                oError = at;
                return false;
            }
            // Long-form BER only, as asdcplib writes and reads frames (its KLReader refuses the short form).
            ui64_t valueLength = 0;
            ui32_t const berLength = Kumu::BER_length(head + 16);
            if (!IsFrameKey(head) || berLength == 0 || berLength > 9 || !Kumu::read_BER(head + 16, &valueLength)) {
                oError = at;
                return false;
            }
            // Compare without adding first: a 9-byte BER can hold a length that would wrap the sum.
            uint64_t const room = track.fileSize - offset - 16 - berLength;  // offset + 25 <= fileSize was checked
            if (valueLength > room || 16 + berLength + valueLength > 0xFFFFFFFFull) {
                oError = at;
                return false;
            }
            uint64_t const total = 16 + static_cast<uint64_t>(berLength) + valueLength;
            item.data.resize(static_cast<size_t>(total));
            if (ASDCP_FAILURE(track.file.Seek(static_cast<Kumu::fpos_t>(offset))) ||
                ASDCP_FAILURE(track.file.Read(item.data.data(), static_cast<ui32_t>(total), &got)) || got != total) {
                oError = at;
                return false;
            }
        }
        item.cryptographicContext = track.cryptographicContext;
        // 6.6.1: stop early once the next item would pass the cap; at least one is always sent.
        uint64_t const size = item.data.size() + item.cryptographicContext.size();
        if (!oSlice.items.empty() && bytes + size > config_.maxBytesPerFetch) {
            oSlice.count = static_cast<uint32_t>(t - iRequest.start);
            return true;
        }
        bytes += size;
        oSlice.items.push_back(std::move(item));
    }
    oSlice.count = static_cast<uint32_t>(end - iRequest.start);
    return true;
}

} // namespace AuxTimeline
} // namespace dcpomatic
