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


#ifndef DCPOMATIC_DCS_SERVER_H
#define DCPOMATIC_DCS_SERVER_H

// The Digital Cinema Server side of ST 430-10 for ST 430-14 Processors. It listens (port 4170 in a theatre, 6.1); each
// ACS that connects gets its own thread, which sends Announce, then Get New Lease, then the caller's commands in order,
// one Request-Response Pair at a time (6.3), and a Get Status when idle for half the lease (7.2.2 Note). A response
// that is late (responseTimeoutMs, 6.3), of another kind, or with another Request ID closes that connection; the ACS
// reconnects. Commands go to every ACS, and the current show, timeline position and output mode are replayed to an ACS
// that connects later.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dcpomatic {
namespace AcsProtocol {

struct DcsConfig {
    std::string deviceDescription = "DCP-o-matic";
    uint32_t leaseSeconds = 60;    // Get New Lease
    int responseTimeoutMs = 2000;  // 6.3
    int busyRetryMs = 500;         // wait before resending Set RPL Location after ACS Busy
};

struct AcsState {
    std::string peer;               // address:port
    std::string deviceDescription;  // from its Announce Response
    bool leaseHeld = false;
    uint32_t playoutId = 0;         // of the show it accepted (Set RPL Location Successful or Processing); 0 none
    bool showAccepted = false;
    uint8_t lastStatus = 0;         // key of the last response
    std::string lastStatusText;
    bool rplFailed = false;         // Set RPL Location answered a stopping code
    bool ready = false;             // RRP successful to Get Status or Update Timeline after showAccepted
};

class DcsServer {
public:
    explicit DcsServer(DcsConfig const &iConfig = DcsConfig());
    ~DcsServer();

    // Listens on iAddress and iPort (0: the system picks one, see Port()). False and oError when it cannot bind.
    bool Start(std::string const &iAddress, uint16_t iPort, std::string &oError);
    uint16_t Port() const { return port_; }
    // Sends each ACS the commands still queued for the current show (Update Timeline, Set Output Mode), then Terminate
    // Lease; then closes every connection and joins the threads.
    void Stop();

    // Set RPL Location to every ACS: Busy is resent every busyRetryMs; Successful or Processing is followed, a second
    // later, by a Get Status every second until RRP successful; any other code, or a Bad Request Response, stops for
    // that ACS (AcsState::rplFailed). Resets the readiness of every ACS. Update Timeline answered Processing restarts
    // the polling; answered Playout ID Mismatch sends the show again. Lease Timeout to any request: a new Get New Lease,
    // then the current show, position and output mode again.
    void LoadShow(uint32_t iPlayoutId, std::string const &iResourceUrl);
    // Set Output Mode to every ACS. False, and nothing sent, with no show, or when enabling before an UpdateTimeline
    // for the current show (7.2.6).
    bool SetOutputMode(bool iEnabled);
    // Update Timeline (no extensions) to every ACS for the current show. False when no show is loaded.
    bool UpdateTimeline(uint64_t iPosition, uint64_t iEditRateNumerator, uint64_t iEditRateDenominator);

    std::vector<AcsState> Acs() const;
    // At least one ACS accepted the current show and every ACS that accepted it is ready. ACS that refused it
    // (rplFailed) or have not answered do not count; see Acs().
    bool AllReady() const;

private:
    struct Command;
    struct Connection;
    struct Worker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;  // set when its Serve has returned
    };
    void AcceptLoop();
    void QueueCurrentState(Connection &iConnection);  // under mutex_
    void Serve(std::shared_ptr<Connection> iConnection);
    void Broadcast(Command const &iCommand);

    // The current show, set by LoadShow; generation counts LoadShow calls.
    struct Show {
        uint64_t generation = 0;
        uint32_t playoutId = 0;
        std::string url;
    };

    struct Timeline {
        uint64_t generation = 0;  // of the show it belongs to; 0 none
        uint64_t position = 0, numerator = 0, denominator = 1;
    };
    struct Output {
        uint64_t generation = 0;
        bool enabled = false;
    };

    DcsConfig config_;
    Show show_;          // guarded by mutex_
    Timeline timeline_;  // the last UpdateTimeline, replayed to a new ACS
    Output output_;      // the last SetOutputMode, replayed to a new ACS
    int listener_ = -1;
    uint16_t port_ = 0;
    bool running_ = false;
    std::thread acceptor_;
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<Connection>> connections_;
    std::vector<Worker> workers_;
};

} // namespace AcsProtocol
} // namespace dcpomatic

#endif
