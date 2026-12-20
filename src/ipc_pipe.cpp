#include "rtlab/ipc_pipe.hpp"

#include <cerrno>
#include <climits>
#include <stdexcept>
#include <time.h>
#include <unistd.h>

namespace rtlab {

static_assert(sizeof(IpcSample) <= PIPE_BUF, "sample must fit in one atomic pipe write");

std::int64_t monotonic_ns() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<std::int64_t>(t.tv_sec) * 1000000000LL + t.tv_nsec;
}

Pipe::Pipe() {
    if (::pipe(fds_) != 0) throw std::runtime_error("pipe() failed");
}

Pipe::~Pipe() {
    for (int& fd : fds_) {
        if (fd >= 0) ::close(fd);
        fd = -1;
    }
}

void Pipe::use_as_reader() {
    if (fds_[1] >= 0) { ::close(fds_[1]); fds_[1] = -1; }
}

void Pipe::use_as_writer() {
    if (fds_[0] >= 0) { ::close(fds_[0]); fds_[0] = -1; }
}

bool Pipe::write_sample(const IpcSample& s) {
    for (;;) {
        ssize_t n = ::write(fds_[1], &s, sizeof(s));   // atomic because sizeof(s) <= PIPE_BUF
        if (n < 0 && errno == EINTR) continue;
        return n == static_cast<ssize_t>(sizeof(s));
    }
}

std::optional<IpcSample> Pipe::read_sample() {
    IpcSample s{};
    auto* p = reinterpret_cast<char*>(&s);
    std::size_t got = 0;
    while (got < sizeof(s)) {
        ssize_t n = ::read(fds_[0], p + got, sizeof(s) - got);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return std::nullopt;   // 0 = all writers closed (end of data)
        got += static_cast<std::size_t>(n);
    }
    return s;
}

}  // namespace rtlab
