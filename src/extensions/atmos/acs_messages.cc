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


#include "acs_messages.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>

#include <poll.h>
#include <sys/socket.h>

namespace dcpomatic {
namespace AcsProtocol {

namespace {

const uint8_t kKeyPrefix[11] = {0x06, 0x0E, 0x2B, 0x34, 0x02, 0x05, 0x01, 0x01, 0x02, 0x07, 0x02};

// Annex A, Table A.2: bytes 12 and 13 of the key.
struct KindBytes {
    Kind kind;
    uint8_t request;   // byte 13 of the request; 0xFF when there is none
    uint8_t response;  // byte 13 of the response
    uint8_t kind1;     // byte 12
};
const KindBytes kKinds[] = {
    {Kind::BadRequest, 0xFF, 0x01, 0x01},     {Kind::Announce, 0x00, 0x01, 0x02},
    {Kind::GetNewLease, 0x02, 0x03, 0x02},    {Kind::GetStatus, 0x04, 0x05, 0x02},
    {Kind::SetRplLocation, 0x06, 0x07, 0x02}, {Kind::SetOutputMode, 0x08, 0x09, 0x02},
    {Kind::UpdateTimeline, 0x0A, 0x0B, 0x02}, {Kind::TerminateLease, 0x0C, 0x0D, 0x02},
};

KindBytes const &BytesOf(Kind iKind)
{
    for (KindBytes const &k : kKinds) {
        if (k.kind == iKind) return k;
    }
    return kKinds[0];
}

class Writer {
public:
    void U8(uint8_t v) { value_.push_back(v); }
    void U32(uint32_t v) { for (int s = 24; s >= 0; s -= 8) value_.push_back(static_cast<uint8_t>(v >> s)); }
    void U64(uint64_t v) { for (int s = 56; s >= 0; s -= 8) value_.push_back(static_cast<uint8_t>(v >> s)); }
    void Ber4(size_t n)
    {
        value_.push_back(0x83);
        value_.push_back(static_cast<uint8_t>(n >> 16));
        value_.push_back(static_cast<uint8_t>(n >> 8));
        value_.push_back(static_cast<uint8_t>(n));
    }
    void Bytes(void const *p, size_t n)
    {
        uint8_t const *b = static_cast<uint8_t const *>(p);
        value_.insert(value_.end(), b, b + n);
    }
    void Status(uint8_t iKey, std::string const &iText)
    {
        U8(iKey);
        Ber4(iText.size());
        Bytes(iText.data(), iText.size());
    }
    std::vector<uint8_t> Pack(uint8_t iKind1, uint8_t iKind2) const
    {
        std::vector<uint8_t> p(kKeyPrefix, kKeyPrefix + 11);
        p.push_back(iKind1);
        p.push_back(iKind2);
        p.insert(p.end(), {0, 0, 0});
        p.push_back(0x83);
        p.push_back(static_cast<uint8_t>(value_.size() >> 16));
        p.push_back(static_cast<uint8_t>(value_.size() >> 8));
        p.push_back(static_cast<uint8_t>(value_.size()));
        p.insert(p.end(), value_.begin(), value_.end());
        return p;
    }

private:
    std::vector<uint8_t> value_;
};

class Reader {
public:
    Reader(uint8_t const *p, size_t n) : p_(p), n_(n) {}
    bool U8(uint8_t &v) { if (!Need(1)) return false; v = p_[pos_++]; return true; }
    bool U32(uint32_t &v)
    {
        if (!Need(4)) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) v = (v << 8) | p_[pos_++];
        return true;
    }
    bool U64(uint64_t &v)
    {
        if (!Need(8)) return false;
        v = 0;
        for (int i = 0; i < 8; ++i) v = (v << 8) | p_[pos_++];
        return true;
    }
    bool Ber4(size_t &n)
    {
        if (!Need(4) || p_[pos_] != 0x83) return false;
        n = (size_t(p_[pos_ + 1]) << 16) | (size_t(p_[pos_ + 2]) << 8) | p_[pos_ + 3];
        pos_ += 4;
        return true;
    }
    bool Text(size_t n, std::string &s)
    {
        if (!Need(n)) return false;
        s.assign(reinterpret_cast<char const *>(p_ + pos_), n);
        pos_ += n;
        return true;
    }
    bool Bytes(size_t n, std::vector<uint8_t> &b)
    {
        if (!Need(n)) return false;
        b.assign(p_ + pos_, p_ + pos_ + n);
        pos_ += n;
        return true;
    }
    bool Status(uint8_t &oKey, std::string &oText)
    {
        size_t n = 0;
        return U8(oKey) && Ber4(n) && Text(n, oText);
    }
    size_t Left() const { return n_ - pos_; }
    bool Done() const { return pos_ == n_; }

private:
    bool Need(size_t n) const { return n_ - pos_ >= n; }
    uint8_t const *p_;
    size_t n_;
    size_t pos_ = 0;
};

// Checks key prefix and pack length; gives bytes 12, 13 and the value.
bool SplitPack(std::vector<uint8_t> const &iPack, uint8_t &oKind1, uint8_t &oKind2, Reader &oValue, std::string &oError)
{
    if (iPack.size() < 20 || !std::equal(kKeyPrefix, kKeyPrefix + 11, iPack.begin()) || iPack[13] || iPack[14] || iPack[15]) {
        oError = "not an ST 430-10 pack key";
        return false;
    }
    if (iPack[16] != 0x83) {
        oError = "pack length is not a 4-byte BER";
        return false;
    }
    size_t const n = (size_t(iPack[17]) << 16) | (size_t(iPack[18]) << 8) | iPack[19];
    if (n != iPack.size() - 20) {
        oError = "pack length disagrees with the pack size";
        return false;
    }
    oKind1 = iPack[11];
    oKind2 = iPack[12];
    oValue = Reader(iPack.data() + 20, n);
    return true;
}

bool Finish(Reader const &iValue, std::string &oError)
{
    if (!iValue.Done()) {
        oError = "bytes left over in the pack";
        return false;
    }
    return true;
}

} // namespace

std::vector<uint8_t> EncodeRequest(Request const &q)
{
    Writer w;
    w.U32(q.requestId);
    switch (q.kind) {
    case Kind::Announce:
        w.U64(static_cast<uint64_t>(q.currentTime));
        w.Bytes(q.deviceDescription.data(), q.deviceDescription.size());
        break;
    case Kind::GetNewLease: w.U32(q.leaseDuration); break;
    case Kind::SetRplLocation:
        w.U32(q.playoutId);
        w.Bytes(q.resourceUrl.data(), q.resourceUrl.size());
        break;
    case Kind::SetOutputMode: w.U8(q.outputEnabled ? 1 : 0); break;
    case Kind::UpdateTimeline:
        w.U32(q.playoutId);
        w.U64(q.timelinePosition);
        w.U64(q.editRateNumerator);
        w.U64(q.editRateDenominator);
        w.U32(0);  // Timeline Extension Count
        break;
    default: break;
    }
    KindBytes const &k = BytesOf(q.kind);
    return w.Pack(k.kind1, k.request);
}

std::vector<uint8_t> EncodeResponse(Response const &r)
{
    Writer w;
    if (r.kind == Kind::BadRequest) {
        w.Ber4(r.requestCopy.size());
        w.Bytes(r.requestCopy.data(), r.requestCopy.size());
    } else {
        w.U32(r.requestId);
        if (r.kind == Kind::Announce) {
            w.U64(static_cast<uint64_t>(r.currentTime));
            w.Ber4(r.deviceDescription.size());
            w.Bytes(r.deviceDescription.data(), r.deviceDescription.size());
        }
    }
    w.Status(r.status, r.statusText);
    KindBytes const &k = BytesOf(r.kind);
    return w.Pack(k.kind1, k.response);
}

bool DecodeResponse(std::vector<uint8_t> const &iPack, Response &oResponse, std::string &oError)
{
    uint8_t k1 = 0, k2 = 0;
    Reader v(nullptr, 0);
    if (!SplitPack(iPack, k1, k2, v, oError)) return false;
    KindBytes const *found = nullptr;
    for (KindBytes const &k : kKinds) {
        if (k.kind1 == k1 && k.response == k2) found = &k;
    }
    if (!found) {
        oError = "not a response key";
        return false;
    }
    Response r;
    r.kind = found->kind;
    bool ok = true;
    if (r.kind == Kind::BadRequest) {
        size_t n = 0;
        ok = v.Ber4(n) && v.Bytes(n, r.requestCopy);
    } else {
        ok = v.U32(r.requestId);
        if (ok && r.kind == Kind::Announce) {
            uint64_t t = 0;
            size_t n = 0;
            ok = v.U64(t) && v.Ber4(n) && v.Text(n, r.deviceDescription);
            r.currentTime = static_cast<int64_t>(t);
        }
    }
    if (!ok || !v.Status(r.status, r.statusText)) {
        oError = "response shorter than its items";
        return false;
    }
    if (!Finish(v, oError)) return false;
    oResponse = r;
    return true;
}

bool DecodeRequest(std::vector<uint8_t> const &iPack, Request &oRequest, std::string &oError)
{
    uint8_t k1 = 0, k2 = 0;
    Reader v(nullptr, 0);
    if (!SplitPack(iPack, k1, k2, v, oError)) return false;
    KindBytes const *found = nullptr;
    for (KindBytes const &k : kKinds) {
        if (k.kind1 == k1 && k.request == k2) found = &k;
    }
    if (!found) {
        oError = "not a request key";
        return false;
    }
    Request q;
    q.kind = found->kind;
    bool ok = v.U32(q.requestId);
    uint8_t mode = 0;
    uint64_t t = 0;
    uint32_t count = 0;
    switch (q.kind) {
    case Kind::Announce:
        ok = ok && v.U64(t) && v.Text(v.Left(), q.deviceDescription);
        q.currentTime = static_cast<int64_t>(t);
        break;
    case Kind::GetNewLease: ok = ok && v.U32(q.leaseDuration); break;
    case Kind::SetRplLocation: ok = ok && v.U32(q.playoutId) && v.Text(v.Left(), q.resourceUrl); break;
    case Kind::SetOutputMode:
        ok = ok && v.U8(mode);
        q.outputEnabled = mode != 0;
        break;
    case Kind::UpdateTimeline:
        ok = ok && v.U32(q.playoutId) && v.U64(q.timelinePosition) && v.U64(q.editRateNumerator) &&
             v.U64(q.editRateDenominator) && v.U32(count);
        if (ok && count != 0) {  // extensions: KLV triplets with a u32 key and a 4-byte BER, skipped
            for (uint32_t i = 0; ok && i < count; ++i) {
                uint32_t key = 0;
                size_t n = 0;
                std::vector<uint8_t> skip;
                ok = v.U32(key) && v.Ber4(n) && v.Bytes(n, skip);
            }
        }
        break;
    default: break;
    }
    if (!ok) {
        oError = "request shorter than its items";
        return false;
    }
    if (!Finish(v, oError)) return false;
    oRequest = q;
    return true;
}

bool ReadPack(int iSocket, int iTimeoutMs, std::vector<uint8_t> &oPack, std::string &oError)
{
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(iTimeoutMs);
    auto readExactly = [&](uint8_t *p, size_t n) {
        size_t got = 0;
        while (got < n) {
            auto const left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
            if (left <= 0) {
                oError = "timeout";
                return false;
            }
            pollfd pfd{iSocket, POLLIN, 0};
            int const pr = poll(&pfd, 1, static_cast<int>(left));
            if (pr < 0 && errno == EINTR) continue;
            if (pr <= 0) {
                oError = pr == 0 ? "timeout" : std::string("poll: ") + std::strerror(errno);
                return false;
            }
            ssize_t const r = recv(iSocket, p + got, n - got, 0);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) {
                oError = r == 0 ? "connection closed" : std::string("recv: ") + std::strerror(errno);
                return false;
            }
            got += static_cast<size_t>(r);
        }
        return true;
    };
    std::vector<uint8_t> pack(20);
    if (!readExactly(pack.data(), 20)) return false;
    if (pack[16] != 0x83) {
        oError = "pack length is not a 4-byte BER";
        return false;
    }
    size_t const n = (size_t(pack[17]) << 16) | (size_t(pack[18]) << 8) | pack[19];
    pack.resize(20 + n);
    if (n && !readExactly(pack.data() + 20, n)) return false;
    oPack.swap(pack);
    return true;
}

} // namespace AcsProtocol
} // namespace dcpomatic
