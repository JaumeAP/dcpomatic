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


#include "auxdata_http_server.h"

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace dcpomatic {
namespace MxfServer {

namespace {

constexpr std::size_t kMaxHeaderBytes = 16 * 1024;
constexpr std::size_t kMaxIgnoredBody = 1024 * 1024; // 6.5.3: a request body is ignored, but it is read to keep the stream

std::string Lower(std::string iText)
{
    for (char &c : iText)
    {
        if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return iText;
}

bool SendAll(int iSocket, void const *iData, std::size_t iSize)
{
    char const *p = static_cast<char const *>(iData);
    while (iSize > 0)
    {
        ssize_t const n = ::send(iSocket, p, iSize, MSG_NOSIGNAL);
        if (n <= 0)
        {
            if (n < 0 && errno == EINTR)
            {
                continue;
            }
            return false;
        }
        p += n;
        iSize -= static_cast<std::size_t>(n);
    }
    return true;
}

bool SendResponse(int iSocket, HttpResponse const &iResponse, bool iKeepAlive, bool iHeadersOnly)
{
    std::string head = "HTTP/1.1 " + std::to_string(iResponse.status) + " " + iResponse.reason + "\r\n";
    if (!iResponse.contentType.empty())
    {
        head += "Content-Type: " + iResponse.contentType + "\r\n";
    }
    if (!iResponse.location.empty())
    {
        head += "Location: " + iResponse.location + "\r\n";
    }
    if (!iResponse.allow.empty())
    {
        head += "Allow: " + iResponse.allow + "\r\n";
    }
    head += "Content-Length: " + std::to_string(iResponse.body.size()) + "\r\n"; // RFC 2616 4.4
    head += iKeepAlive ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n";
    return SendAll(iSocket, head.data(), head.size()) &&
           (iHeadersOnly || iResponse.body.empty() || SendAll(iSocket, iResponse.body.data(), iResponse.body.size()));
}

} // namespace

HttpServer::HttpServer(AuxDataTimeline &iTimeline) : timeline_(iTimeline) {}

HttpServer::~HttpServer()
{
    Stop();
}

bool HttpServer::Start(std::string const &iAddress, uint16_t iPort, std::string &oError)
{
    if (running_)
    {
        oError = "already started";
        return false;
    }
    int const listener = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
    {
        oError = std::string("socket: ") + std::strerror(errno);
        return false;
    }
    int yes = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    sockaddr_in address;
    std::memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_port = htons(iPort);
    if (::inet_pton(AF_INET, iAddress.c_str(), &address.sin_addr) != 1)
    {
        ::close(listener);
        oError = "not an IPv4 address: " + iAddress;
        return false;
    }
    if (::bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof address) < 0 || ::listen(listener, 16) < 0)
    {
        oError = std::string("bind or listen on ") + iAddress + ":" + std::to_string(iPort) + ": " + std::strerror(errno);
        ::close(listener);
        return false;
    }
    socklen_t length = sizeof address;
    ::getsockname(listener, reinterpret_cast<sockaddr *>(&address), &length);
    port_ = ntohs(address.sin_port);
    listener_ = listener;
    running_ = true;
    acceptor_ = std::thread(&HttpServer::AcceptLoop, this);
    return true;
}

void HttpServer::Stop()
{
    if (!running_.exchange(false))
    {
        return;
    }
    // shutdown() wakes accept() on Linux; on macOS it fails with ENOTCONN and accept() stays blocked, so the acceptor
    // is also woken by one connection to the listener itself (it sees running_ false and closes it).
    sockaddr_in self;
    std::memset(&self, 0, sizeof self);
    socklen_t selfLength = sizeof self;
    bool const haveSelf = ::getsockname(listener_, reinterpret_cast<sockaddr *>(&self), &selfLength) == 0;
    ::shutdown(listener_, SHUT_RDWR);
    if (haveSelf)
    {
        if (self.sin_addr.s_addr == htonl(INADDR_ANY))
        {
            self.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        }
        int const waker = ::socket(AF_INET, SOCK_STREAM, 0);
        if (waker >= 0)
        {
            (void)::connect(waker, reinterpret_cast<sockaddr *>(&self), sizeof self); // best effort
            ::close(waker);
        }
    }
    if (acceptor_.joinable())
    {
        acceptor_.join();
    }
    ::close(listener_);
    listener_ = -1;
    std::vector<Worker> workers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (int s : sockets_)
        {
            ::shutdown(s, SHUT_RDWR); // wakes recv()
        }
        workers.swap(workers_);
    }
    for (Worker &worker : workers)
    {
        worker.thread.join();
    }
}

void HttpServer::AcceptLoop()
{
    while (running_)
    {
        int const client = ::accept(listener_, nullptr, nullptr);
        if (client < 0)
        {
            int const e = errno;
            if (!running_)
            {
                return; // listener shut down by Stop
            }
            if (e == EMFILE || e == ENFILE || e == ENOBUFS || e == ENOMEM)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            continue; // EINTR, ECONNABORTED, EPROTO and the like: keep accepting
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_)
        {
            ::close(client);
            return;
        }
        sockets_.push_back(client);
        // Join the threads of connections that have ended, so they do not pile up across connections.
        for (auto it = workers_.begin(); it != workers_.end();)
        {
            if (*it->done)
            {
                it->thread.join();
                it = workers_.erase(it);
            }
            else
            {
                ++it;
            }
        }
        Worker w;
        w.done = std::make_shared<std::atomic<bool>>(false);
        auto done = w.done;
        w.thread = std::thread([this, client, done]() {
            Serve(client);
            *done = true;
        });
        workers_.push_back(std::move(w));
    }
}

void HttpServer::Serve(int iSocket)
{
    std::string buffer;
    bool open = true;
    while (open && running_)
    {
        // The request line and headers, up to the empty line.
        std::size_t headEnd;
        while ((headEnd = buffer.find("\r\n\r\n")) == std::string::npos)
        {
            if (buffer.size() > kMaxHeaderBytes)
            {
                HttpResponse tooLarge;
                tooLarge.status = 431;
                tooLarge.reason = "Request Header Fields Too Large";
                SendResponse(iSocket, tooLarge, false, false);
                open = false;
                break;
            }
            char chunk[4096];
            ssize_t const n = ::recv(iSocket, chunk, sizeof chunk, 0);
            if (n < 0 && errno == EINTR)
            {
                continue;
            }
            if (n <= 0)
            {
                open = false;
                break;
            }
            buffer.append(chunk, static_cast<std::size_t>(n));
        }
        if (!open)
        {
            break;
        }
        std::string const head = buffer.substr(0, headEnd);
        buffer.erase(0, headEnd + 4);

        // Request line: METHOD SP request-target SP HTTP/1.x
        std::size_t const lineEnd = head.find("\r\n");
        std::string const line = head.substr(0, lineEnd);
        std::size_t const sp1 = line.find(' ');
        std::size_t const sp2 = sp1 == std::string::npos ? sp1 : line.find(' ', sp1 + 1);
        if (sp2 == std::string::npos || line.compare(sp2 + 1, 5, "HTTP/") != 0)
        {
            HttpResponse bad;
            bad.status = 400;
            bad.reason = "Bad Request";
            SendResponse(iSocket, bad, false, false);
            break;
        }
        std::string const method = line.substr(0, sp1);
        std::string const target = line.substr(sp1 + 1, sp2 - sp1 - 1);
        bool const http10 = line.compare(sp2 + 1, std::string::npos, "HTTP/1.0") == 0;

        // Headers: only Content-Length, Transfer-Encoding and Connection matter.
        std::size_t contentLength = 0;
        bool transferCoded = false;
        bool keepAlive = !http10;
        std::size_t position = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
        while (position < head.size())
        {
            std::size_t end = head.find("\r\n", position);
            if (end == std::string::npos)
            {
                end = head.size();
            }
            std::string const header = head.substr(position, end - position);
            std::size_t const colon = header.find(':');
            if (colon != std::string::npos)
            {
                std::string const name = Lower(header.substr(0, colon));
                std::string value = header.substr(colon + 1);
                value.erase(0, value.find_first_not_of(" \t"));
                if (name == "content-length")
                {
                    contentLength = static_cast<std::size_t>(std::strtoull(value.c_str(), nullptr, 10));
                }
                else if (name == "transfer-encoding")
                {
                    std::string v = Lower(value);
                    v.erase(v.find_last_not_of(" \t") + 1);
                    if (v != "identity")
                    {
                        transferCoded = true;
                    }
                }
                else if (name == "connection")
                {
                    std::string const v = Lower(value);
                    if (v.find("close") != std::string::npos)
                    {
                        keepAlive = false;
                    }
                    else if (v.find("keep-alive") != std::string::npos)
                    {
                        keepAlive = true;
                    }
                }
            }
            position = end + 2;
        }
        if (transferCoded) // RFC 7230 3.3.1: no transfer coding is understood, so the body cannot be delimited
        {
            HttpResponse notImplemented;
            notImplemented.status = 501;
            notImplemented.reason = "Not Implemented";
            SendResponse(iSocket, notImplemented, false, false);
            break;
        }
        if (contentLength > kMaxIgnoredBody)
        {
            HttpResponse tooLarge;
            tooLarge.status = 413;
            tooLarge.reason = "Payload Too Large";
            SendResponse(iSocket, tooLarge, false, false);
            break;
        }
        while (buffer.size() < contentLength) // the body is ignored (6.5.3) but read
        {
            char chunk[4096];
            ssize_t const n = ::recv(iSocket, chunk, sizeof chunk, 0);
            if (n < 0 && errno == EINTR)
            {
                continue;
            }
            if (n <= 0)
            {
                open = false;
                break;
            }
            buffer.append(chunk, static_cast<std::size_t>(n));
        }
        if (!open)
        {
            break;
        }
        buffer.erase(0, contentLength);

        HttpResponse const response = HandleRequest(method, target, timeline_);
        if (!SendResponse(iSocket, response, keepAlive, method == "HEAD") || !keepAlive)
        {
            break;
        }
    }
    // Out of sockets_ before the close, so that Stop never shuts down a descriptor that is already reused.
    std::lock_guard<std::mutex> lock(mutex_);
    for (std::size_t i = 0; i < sockets_.size(); ++i)
    {
        if (sockets_[i] == iSocket)
        {
            sockets_.erase(sockets_.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    ::close(iSocket);
}

} // namespace MxfServer
} // namespace dcpomatic
