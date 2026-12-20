// tcp.hpp
// Small RAII wrappers around BSD sockets for a TCP/IP client and server.
//
// RAII = "Resource Acquisition Is Initialization": the object owns the file
// descriptor and closes it in its destructor, so we can't leak sockets.
//
// TCP is a BYTE STREAM, not a message stream: one send() of 23 bytes may
// arrive as 10 + 13 bytes. That's why we "frame" messages (fixed header with
// a length field) and use read_exact() to collect exactly N bytes.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "rtlab/telemetry.hpp"

namespace rtlab {

class Socket {
public:
    explicit Socket(int fd = -1) : fd_(fd) {}
    ~Socket();
    Socket(Socket&& other) noexcept;              // movable...
    Socket& operator=(Socket&& other) noexcept;
    Socket(const Socket&) = delete;               // ...but not copyable
    Socket& operator=(const Socket&) = delete;

    int fd() const { return fd_; }
    bool valid() const { return fd_ >= 0; }

    bool write_all(const std::vector<std::uint8_t>& data);    // loop until every byte is sent
    bool read_exact(std::uint8_t* buf, std::size_t n);         // loop until n bytes arrive
    // Read one frame: header first, then exactly payload_len bytes.
    std::optional<std::pair<FrameHeader, std::vector<std::uint8_t>>> read_frame();

private:
    int fd_;
};

class TcpServer {
public:
    // Bind to 127.0.0.1:port. port = 0 asks the OS for any free port.
    explicit TcpServer(std::uint16_t port = 0);
    std::uint16_t port() const { return port_; }
    Socket accept_client();   // blocks until a client connects

private:
    Socket listen_sock_;
    std::uint16_t port_ = 0;
};

class TcpClient {
public:
    static Socket connect_to(const std::string& host, std::uint16_t port);
};

}  // namespace rtlab
