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


#include "dcs_server.h"

#include "acs_messages.h"

#include <arpa/inet.h>
#include <cerrno>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <ctime>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace dcpomatic {
namespace AcsProtocol {

struct DcsServer::Command {
    enum Type { Show, Timeline, Output } type = Show;
    uint64_t generation = 0;  // of the show it belongs to
    uint32_t playoutId = 0;
    std::string url;          // Show
    uint64_t position = 0, numerator = 0, denominator = 1;  // Timeline
    bool enabled = false;     // Output
};

struct DcsServer::Connection {
    using Clock = std::chrono::steady_clock;
    int socket = -1;
    AcsState state;  // guarded by the server mutex
    std::deque<Command> queue;
    std::condition_variable wake;
    bool stopping = false;
    uint32_t nextId = 1;
    bool closed = false;
    bool needLease = false;  // the ACS answered Lease Timeout: a new Get New Lease, then the current state again
    // Set RPL Location still to be accepted, and when to send it (Busy retry).
    bool pendingShow = false;
    Command show;
    Clock::time_point nextRpl;
    // Get Status polling after an accepted show, until RRP successful.
    bool polling = false;
    Clock::time_point nextPoll;
    Clock::time_point lastRequest;
};

namespace {

bool SendAll(int iSocket, std::vector<uint8_t> const &iBytes)
{
    size_t sent = 0;
    while (sent < iBytes.size()) {
        ssize_t const n = ::send(iSocket, iBytes.data() + sent, iBytes.size() - sent, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

} // namespace

DcsServer::DcsServer(DcsConfig const &iConfig) : config_(iConfig) {}

DcsServer::~DcsServer() { Stop(); }

bool DcsServer::Start(std::string const &iAddress, uint16_t iPort, std::string &oError)
{
    listener_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener_ < 0) {
        oError = std::string("socket: ") + std::strerror(errno);
        return false;
    }
    int one = 1;
    ::setsockopt(listener_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(iPort);
    if (::inet_pton(AF_INET, iAddress.c_str(), &address.sin_addr) != 1 ||
        ::bind(listener_, reinterpret_cast<sockaddr *>(&address), sizeof address) != 0 || ::listen(listener_, 16) != 0) {
        oError = "cannot listen on " + iAddress + ":" + std::to_string(iPort) + ": " + std::strerror(errno);
        ::close(listener_);
        listener_ = -1;
        return false;
    }
    socklen_t length = sizeof address;
    ::getsockname(listener_, reinterpret_cast<sockaddr *>(&address), &length);
    port_ = ntohs(address.sin_port);
    running_ = true;
    acceptor_ = std::thread([this]() { AcceptLoop(); });
    return true;
}

void DcsServer::AcceptLoop()
{
    for (;;) {
        sockaddr_in peer{};
        socklen_t length = sizeof peer;
        int const s = ::accept(listener_, reinterpret_cast<sockaddr *>(&peer), &length);
        if (s < 0) {
            int const e = errno;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (!running_) return;  // listener shut down by Stop
            }
            if (e == EMFILE || e == ENFILE || e == ENOBUFS || e == ENOMEM)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;  // EINTR, ECONNABORTED, EPROTO and the like: keep accepting
        }
        char text[INET_ADDRSTRLEN] = {0};
        ::inet_ntop(AF_INET, &peer.sin_addr, text, sizeof text);
        auto c = std::make_shared<Connection>();
        c->socket = s;
        c->state.peer = std::string(text) + ":" + std::to_string(ntohs(peer.sin_port));
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) {
            ::close(s);
            return;
        }
        QueueCurrentState(*c);  // run after its lease; commands broadcast later queue behind it
        connections_.push_back(c);
        // Join the threads of connections that have ended, so they do not pile up across reconnects.
        for (auto it = workers_.begin(); it != workers_.end();) {
            if (*it->done) {
                it->thread.join();
                it = workers_.erase(it);
            } else {
                ++it;
            }
        }
        Worker w;
        w.done = std::make_shared<std::atomic<bool>>(false);
        auto done = w.done;
        w.thread = std::thread([this, c, done]() {
            Serve(c);
            *done = true;
        });
        workers_.push_back(std::move(w));
    }
}

void DcsServer::QueueCurrentState(Connection &c)  // under mutex_
{
    if (!show_.generation) return;
    Command show;
    show.type = Command::Show;
    show.generation = show_.generation;
    show.playoutId = show_.playoutId;
    show.url = show_.url;
    c.queue.push_back(show);
    if (timeline_.generation == show_.generation) {
        Command t;
        t.type = Command::Timeline;
        t.generation = show_.generation;
        t.playoutId = show_.playoutId;
        t.position = timeline_.position;
        t.numerator = timeline_.numerator;
        t.denominator = timeline_.denominator;
        c.queue.push_back(t);
    }
    if (output_.generation == show_.generation) {
        Command o;
        o.type = Command::Output;
        o.generation = show_.generation;
        o.enabled = output_.enabled;
        c.queue.push_back(o);
    }
}

void DcsServer::Serve(std::shared_ptr<Connection> c)
{
    // One RRP: send, wait for the response of the same kind and Request ID.
    auto rrp = [&](Request q, Response &r) {
        q.requestId = c->nextId++;
        if (c->nextId == 0) c->nextId = 1;
        std::vector<uint8_t> pack;
        std::string err;
        if (!SendAll(c->socket, EncodeRequest(q)) || !ReadPack(c->socket, config_.responseTimeoutMs, pack, err) ||
            !DecodeResponse(pack, r, err))
            return false;
        if (r.kind == Kind::BadRequest) {  // kept on the connection, reported as the status
            std::lock_guard<std::mutex> lock(mutex_);
            c->state.lastStatus = r.status;
            c->state.lastStatusText = r.statusText;
            return true;
        }
        if (r.kind != q.kind || r.requestId != q.requestId) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        c->state.lastStatus = r.status;
        c->state.lastStatusText = r.statusText;
        if (r.status == static_cast<uint8_t>(StatusKey::LeaseTimeout) && q.kind != Kind::TerminateLease) c->needLease = true;
        return true;
    };
    // Get New Lease; ACS Busy is retried up to 10 times (6.3). False on any other answer.
    auto lease = [&](Response &r) {
        for (int attempt = 0; attempt < 10; ++attempt) {
            Request q;
            q.kind = Kind::GetNewLease;
            q.leaseDuration = config_.leaseSeconds;
            if (!rrp(q, r) || r.kind != Kind::GetNewLease) return false;
            if (r.status == static_cast<uint8_t>(StatusKey::Successful)) return true;
            if (r.status != static_cast<uint8_t>(StatusKey::Busy)) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(config_.busyRetryMs));
        }
        return false;
    };

    bool alive = true;
    Request announce;
    announce.kind = Kind::Announce;
    announce.currentTime = static_cast<int64_t>(std::time(nullptr));
    announce.deviceDescription = config_.deviceDescription;
    Response r;
    alive = rrp(announce, r) && r.kind == Kind::Announce;
    if (alive) {
        std::lock_guard<std::mutex> lock(mutex_);
        c->state.deviceDescription = r.deviceDescription;
    }
    if (alive) {
        alive = lease(r);
        if (alive) {
            std::lock_guard<std::mutex> lock(mutex_);
            c->state.leaseHeld = true;
        }
    }
    using Clock = Connection::Clock;
    c->lastRequest = Clock::now();
    auto current = [&](Command const &iShow) { return iShow.generation == show_.generation; };  // under mutex_
    while (alive) {
        std::unique_lock<std::mutex> lock(mutex_);
        Clock::time_point deadline = c->lastRequest + std::chrono::milliseconds(config_.leaseSeconds * 500u);
        if (c->pendingShow) deadline = std::min(deadline, c->nextRpl);
        if (c->polling) deadline = std::min(deadline, c->nextPoll);
        // Commands wait while a Set RPL Location is pending, except a newer show that replaces it.
        auto runnable = [&]() { return !c->queue.empty() && (!c->pendingShow || c->queue.front().type == Command::Show); };
        // Wake in short steps to notice an ACS that went away: it never sends unsolicited data.
        while (!c->stopping && !c->needLease && !runnable() && Clock::now() < deadline) {
            c->wake.wait_until(lock, std::min(deadline, Clock::now() + std::chrono::milliseconds(200)),
                               [&]() { return c->stopping || c->needLease || runnable(); });
            pollfd pfd{c->socket, POLLIN, 0};
            if (::poll(&pfd, 1, 0) > 0) {
                alive = false;
                break;
            }
        }
        if (!alive) break;
        if (c->stopping) {
            // The commands still queued go first (the end of a show), then Terminate Lease; a pending show is dropped.
            while (alive && !c->queue.empty()) {
                Command const command = c->queue.front();
                c->queue.pop_front();
                if (command.type == Command::Show || !current(command)) continue;
                lock.unlock();
                Request q;
                if (command.type == Command::Timeline) {
                    q.kind = Kind::UpdateTimeline;
                    q.playoutId = command.playoutId;
                    q.timelinePosition = command.position;
                    q.editRateNumerator = command.numerator;
                    q.editRateDenominator = command.denominator;
                } else {
                    q.kind = Kind::SetOutputMode;
                    q.outputEnabled = command.enabled;
                }
                alive = rrp(q, r);
                lock.lock();
            }
            lock.unlock();
            if (!alive) break;
            Request terminate;
            terminate.kind = Kind::TerminateLease;
            rrp(terminate, r);
            break;
        }
        if (c->needLease) {  // 7.2.2: the ACS purged the lease and its data: a new lease, then the current state
            c->needLease = false;
            c->state.leaseHeld = false;
            c->state.showAccepted = false;
            c->state.ready = false;
            c->pendingShow = false;
            c->polling = false;
            lock.unlock();
            alive = lease(r);
            c->lastRequest = Clock::now();
            if (!alive) break;
            lock.lock();
            c->state.leaseHeld = true;
            c->queue.clear();
            QueueCurrentState(*c);
            continue;
        }
        if (runnable()) {
            Command const command = c->queue.front();
            c->queue.pop_front();
            if (!current(command)) continue;  // superseded by a newer LoadShow
            if (command.type == Command::Show) {
                c->pendingShow = true;
                c->show = command;
                c->nextRpl = Clock::now();
                c->polling = false;
                continue;
            }
            lock.unlock();
            Request q;
            if (command.type == Command::Timeline) {
                q.kind = Kind::UpdateTimeline;
                q.playoutId = command.playoutId;
                q.timelinePosition = command.position;
                q.editRateNumerator = command.numerator;
                q.editRateDenominator = command.denominator;
            } else {
                q.kind = Kind::SetOutputMode;
                q.outputEnabled = command.enabled;
            }
            alive = rrp(q, r);
            c->lastRequest = Clock::now();
            if (alive && r.kind == Kind::UpdateTimeline) {
                lock.lock();
                if (c->state.showAccepted && current(command)) {
                    c->state.ready = r.status == static_cast<uint8_t>(StatusKey::Successful);
                    if (r.status == static_cast<uint8_t>(StatusKey::Processing)) {  // buffering again: poll
                        c->polling = true;
                        c->nextPoll = Clock::now() + std::chrono::seconds(1);
                    } else if (r.status == static_cast<uint8_t>(StatusKey::PlayoutIdMismatch)) {  // no RPL: send the show
                        c->state.showAccepted = false;
                        c->pendingShow = true;
                        c->show.type = Command::Show;
                        c->show.generation = show_.generation;
                        c->show.playoutId = show_.playoutId;
                        c->show.url = show_.url;
                        c->nextRpl = Clock::now();
                        c->polling = false;
                    }
                }
            }
            continue;
        }
        Clock::time_point const now = Clock::now();
        if (c->pendingShow && !current(c->show)) {
            c->pendingShow = false;
            continue;
        }
        if (c->pendingShow && now >= c->nextRpl) {
            Command const show = c->show;
            lock.unlock();
            Request rpl;
            rpl.kind = Kind::SetRplLocation;
            rpl.playoutId = show.playoutId;
            rpl.resourceUrl = show.url;
            alive = rrp(rpl, r);
            c->lastRequest = Clock::now();
            if (!alive) continue;
            lock.lock();
            if (!current(show)) continue;  // a newer LoadShow came meanwhile
            if (r.kind == Kind::BadRequest) {  // the ACS did not understand it: as a stopping code
                c->pendingShow = false;
                c->state.rplFailed = true;
                continue;
            }
            if (r.status == static_cast<uint8_t>(StatusKey::Busy)) {
                c->nextRpl = Clock::now() + std::chrono::milliseconds(config_.busyRetryMs);
            } else if (r.status == static_cast<uint8_t>(StatusKey::Successful) ||
                       r.status == static_cast<uint8_t>(StatusKey::Processing)) {
                c->pendingShow = false;
                c->state.showAccepted = true;
                c->state.playoutId = show.playoutId;
                c->polling = true;
                c->nextPoll = Clock::now() + std::chrono::seconds(1);  // let the ACS see the new show first
            } else {
                c->pendingShow = false;
                // Lease Timeout is no stopping code: the re-lease sends the show again.
                if (r.status != static_cast<uint8_t>(StatusKey::LeaseTimeout)) c->state.rplFailed = true;
            }
            continue;
        }
        if (c->polling && now < c->nextPoll && now < deadline) continue;
        // A Get Status: polling an accepted show, or keeping the lease alive.
        lock.unlock();
        Request status;
        status.kind = Kind::GetStatus;
        alive = rrp(status, r);
        c->lastRequest = Clock::now();
        if (!alive) continue;
        lock.lock();
        if (r.kind == Kind::BadRequest) {  // the ACS does not understand Get Status: stop polling it
            c->polling = false;
            continue;
        }
        if (c->state.showAccepted) c->state.ready = r.status == static_cast<uint8_t>(StatusKey::Successful);
        if (c->polling) {
            if (c->state.ready) c->polling = false;
            else c->nextPoll = Clock::now() + std::chrono::seconds(1);
        } else if (c->state.showAccepted && !c->state.ready) {  // a keep-alive found the ACS not ready: poll again
            c->polling = true;
            c->nextPoll = Clock::now() + std::chrono::seconds(1);
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    ::shutdown(c->socket, SHUT_RDWR);
    ::close(c->socket);
    c->closed = true;
    for (auto it = connections_.begin(); it != connections_.end(); ++it) {
        if (it->get() == c.get()) {
            connections_.erase(it);
            break;
        }
    }
}

void DcsServer::Stop()
{
    std::vector<Worker> workers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) return;
        running_ = false;
        for (auto &c : connections_) {
            c->stopping = true;  // each thread sends Terminate Lease, then closes
            c->wake.notify_all();
        }
    }
    // shutdown() wakes accept() on Linux; on macOS it fails with ENOTCONN and accept() stays blocked, so the acceptor
    // is also woken by one connection to the listener itself (it sees running_ false and closes it).
    sockaddr_in self{};
    socklen_t selfLength = sizeof self;
    bool const haveSelf = ::getsockname(listener_, reinterpret_cast<sockaddr *>(&self), &selfLength) == 0;
    ::shutdown(listener_, SHUT_RDWR);  // the fd is closed only once the acceptor has ended
    if (haveSelf) {
        if (self.sin_addr.s_addr == htonl(INADDR_ANY)) self.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int const waker = ::socket(AF_INET, SOCK_STREAM, 0);
        if (waker >= 0) {
            (void)::connect(waker, reinterpret_cast<sockaddr *>(&self), sizeof self);  // best effort
            ::close(waker);
        }
    }
    if (acceptor_.joinable()) acceptor_.join();
    ::close(listener_);
    listener_ = -1;
    // Each thread may still finish the request in flight, send its queued commands and Terminate Lease, one response
    // timeout each. A thread without a lease (in its handshake, or re-leasing after Lease Timeout) may first need
    // Announce and up to 10 Get New Lease, each Busy followed by a wait, and a re-lease queues the current state again
    // (at most 3 commands). Past that, force the sockets closed.
    int64_t budgetMs = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto const &c : connections_) {
            int64_t const queued = static_cast<int64_t>(c->queue.size());
            int64_t ms = static_cast<int64_t>(config_.responseTimeoutMs) * (queued + 2);
            if (!c->state.leaseHeld)
                ms = static_cast<int64_t>(config_.responseTimeoutMs) * (1 + 10 + std::max<int64_t>(queued, 3) + 1) +
                     static_cast<int64_t>(config_.busyRetryMs) * 10;
            budgetMs = std::max(budgetMs, ms);
        }
    }
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(budgetMs + 500);
    for (;;) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (connections_.empty()) break;
            if (std::chrono::steady_clock::now() >= deadline) {
                for (auto &c : connections_) ::shutdown(c->socket, SHUT_RDWR);
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        workers.swap(workers_);
    }
    for (auto &w : workers) w.thread.join();
}

void DcsServer::Broadcast(Command const &iCommand)  // under mutex_
{
    for (auto &c : connections_) {
        c->queue.push_back(iCommand);
        c->wake.notify_all();
    }
}

void DcsServer::LoadShow(uint32_t iPlayoutId, std::string const &iResourceUrl)
{
    std::lock_guard<std::mutex> lock(mutex_);
    ++show_.generation;
    show_.playoutId = iPlayoutId;
    show_.url = iResourceUrl;
    for (auto &c : connections_) {
        c->state.showAccepted = false;
        c->state.ready = false;
        c->state.rplFailed = false;
        c->state.playoutId = 0;
    }
    Command command;
    command.type = Command::Show;
    command.generation = show_.generation;
    command.playoutId = iPlayoutId;
    command.url = iResourceUrl;
    Broadcast(command);
}

bool DcsServer::SetOutputMode(bool iEnabled)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (show_.generation == 0) return false;
    if (iEnabled && timeline_.generation != show_.generation) return false;  // 7.2.6: enabling needs a position
    output_.generation = show_.generation;
    output_.enabled = iEnabled;
    Command command;
    command.type = Command::Output;
    command.generation = show_.generation;
    command.enabled = iEnabled;
    Broadcast(command);
    return true;
}

bool DcsServer::UpdateTimeline(uint64_t iPosition, uint64_t iEditRateNumerator, uint64_t iEditRateDenominator)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (show_.generation == 0) return false;
    timeline_.generation = show_.generation;
    timeline_.position = iPosition;
    timeline_.numerator = iEditRateNumerator;
    timeline_.denominator = iEditRateDenominator;
    Command command;
    command.type = Command::Timeline;
    command.generation = show_.generation;
    command.playoutId = show_.playoutId;
    command.position = iPosition;
    command.numerator = iEditRateNumerator;
    command.denominator = iEditRateDenominator;
    Broadcast(command);
    return true;
}

std::vector<AcsState> DcsServer::Acs() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<AcsState> out;
    for (auto const &c : connections_) out.push_back(c->state);
    return out;
}

bool DcsServer::AllReady() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (show_.generation == 0) return false;
    size_t accepted = 0;
    for (auto const &c : connections_) {
        if (!c->state.showAccepted || c->state.playoutId != show_.playoutId) continue;
        ++accepted;
        if (!c->state.ready) return false;
    }
    return accepted > 0;
}

} // namespace AcsProtocol
} // namespace dcpomatic
