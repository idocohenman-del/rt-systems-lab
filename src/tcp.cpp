#include "rtlab/tcp.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdexcept>
#include <sys/socket.h>
#include <unistd.h>

namespace rtlab {

Socket::~Socket() {
    if (fd_ >= 0) ::close(fd_);
}

Socket::Socket(Socket&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        if (fd_ >= 0) ::close(fd_);
        fd_ = other.fd_;
        other.fd_ = -1;
    }
    return *this;
}

bool Socket::write_all(const std::vector<std::uint8_t>& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        // MSG_NOSIGNAL: if the peer closed, return an error instead of killing us with SIGPIPE.
        ssize_t n = ::send(fd_, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

bool Socket::read_exact(std::uint8_t* buf, std::size_t n) {
    std::size_t got = 0;
    while (got < n) {
        ssize_t r = ::recv(fd_, buf + got, n - got, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;   // 0 = peer closed the connection
        got += static_cast<std::size_t>(r);
    }
    return true;
}

std::optional<std::pair<FrameHeader, std::vector<std::uint8_t>>> Socket::read_frame() {
    std::uint8_t hdr[kHeaderSize];
    if (!read_exact(hdr, kHeaderSize)) return std::nullopt;
    auto h = decode_header(hdr);
    if (!h) return std::nullopt;   // bad magic/version: drop the connection
    std::vector<std::uint8_t> payload(h->payload_len);
    if (h->payload_len > 0 && !read_exact(payload.data(), payload.size())) return std::nullopt;
    return std::make_pair(*h, std::move(payload));
}

TcpServer::TcpServer(std::uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) throw std::runtime_error("socket() failed");
    listen_sock_ = Socket(fd);

    int yes = 1;   // allow quick restart on the same port
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // 127.0.0.1 only
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
        throw std::runtime_error(std::string("bind() failed: ") + std::strerror(errno));
    if (::listen(fd, 4) < 0) throw std::runtime_error("listen() failed");

    socklen_t len = sizeof(addr);   // find out which port we actually got
    ::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len);
    port_ = ntohs(addr.sin_port);
}

Socket TcpServer::accept_client() {
    int c = ::accept(listen_sock_.fd(), nullptr, nullptr);
    if (c < 0) throw std::runtime_error("accept() failed");
    int yes = 1;   // disable Nagle's algorithm: send small frames immediately (lower latency)
    ::setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    return Socket(c);
}

Socket TcpClient::connect_to(const std::string& host, std::uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) throw std::runtime_error("socket() failed");
    Socket s(fd);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) throw std::runtime_error("bad address");
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
        throw std::runtime_error(std::string("connect() failed: ") + std::strerror(errno));
    int yes = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    return s;
}

}  // namespace rtlab
