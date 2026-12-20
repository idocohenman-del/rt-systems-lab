// ipc_pipe.hpp
// Inter-Process Communication (IPC) with a POSIX pipe.
//
// A pipe is a one-way channel inside the kernel: one end writes bytes, the
// other end reads them. After fork(), the parent and the child each keep one
// end, so two separate PROCESSES can exchange data.
//
// Writes of up to PIPE_BUF bytes (4096 on Linux) are ATOMIC: a small
// fixed-size record is never split or mixed with another writer's record.
#pragma once

#include <cstdint>
#include <optional>

namespace rtlab {

// A fixed-size record we send through the pipe. Same machine, same layout,
// so we can send the struct's bytes directly (no byte-order conversion).
struct IpcSample {
    std::uint32_t sequence;
    std::int32_t value_milli;
    std::int64_t sent_ns;   // CLOCK_MONOTONIC time when written, to measure transfer latency
};

class Pipe {
public:
    Pipe();    // creates the pipe (throws on failure)
    ~Pipe();
    Pipe(const Pipe&) = delete;
    Pipe& operator=(const Pipe&) = delete;

    // Call in the process that only reads / only writes, to close the unused end.
    // Closing the unused write end matters: the reader only sees "end of data"
    // once EVERY write end is closed.
    void use_as_reader();
    void use_as_writer();

    bool write_sample(const IpcSample& s);
    std::optional<IpcSample> read_sample();   // nullopt when the writer has closed

private:
    int fds_[2] = {-1, -1};   // fds_[0] = read end, fds_[1] = write end
};

std::int64_t monotonic_ns();

}  // namespace rtlab
