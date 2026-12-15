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


#ifndef DCPOMATIC_AUXDATA_HTTP_SERVER_H
#define DCPOMATIC_AUXDATA_HTTP_SERVER_H

// A small HTTP/1.1 server (RFC 2616, as ST 430-14 6.1 asks) on POSIX sockets that answers with HandleRequest. One thread
// accepts, one thread per connection; connections are persistent (RFC 2616 8.1) until the client says "Connection: close"
// or goes quiet. No TLS: HTTP over TLS 1.0 (RFC 2818, also in 6.1) is not here, and TLS 1.0 should be fronted by a proxy
// or added with a TLS library; HTTP is the protocol a Processor starts with (6.4).

#include "auxdata_server.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dcpomatic {
namespace MxfServer {

class HttpServer {
public:
    explicit HttpServer(AuxDataTimeline &iTimeline);
    ~HttpServer();

    // Listens on iAddress ("0.0.0.0" for every interface, "127.0.0.1" for this machine) and iPort (0: the system
    // picks one, see Port()). False and oError set when the socket cannot be bound.
    bool Start(std::string const &iAddress, uint16_t iPort, std::string &oError);
    uint16_t Port() const { return port_; }
    // Closes the listener and every connection, and waits for the threads.
    void Stop();

private:
    struct Worker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done; // set when its Serve has returned
    };
    void AcceptLoop();
    void Serve(int iSocket);

    AuxDataTimeline &timeline_;
    int listener_ = -1;
    uint16_t port_ = 0;
    std::atomic<bool> running_{false};
    std::thread acceptor_;
    std::mutex mutex_;
    std::vector<Worker> workers_;
    std::vector<int> sockets_;
};

} // namespace MxfServer
} // namespace dcpomatic

#endif // #ifndef DCPOMATIC_AUXDATA_HTTP_SERVER_H
