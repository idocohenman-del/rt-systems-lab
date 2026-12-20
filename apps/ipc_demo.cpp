// ipc_demo: a PRODUCER process sends sensor samples to a CONSUMER process
// through a POSIX pipe, and the consumer measures how long each transfer took.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>

#include "rtlab/ipc_pipe.hpp"
#include "rtlab/latency_stats.hpp"

using namespace rtlab;

int main(int argc, char** argv) {
    int count = (argc > 1) ? std::atoi(argv[1]) : 1000;
    Pipe pipe;

    pid_t pid = fork();   // from here on there are TWO processes running this code
    if (pid < 0) { std::perror("fork"); return 1; }

    if (pid == 0) {
        // ---- child = producer ----
        pipe.use_as_writer();
        for (int i = 0; i < count; ++i) {
            IpcSample s{static_cast<std::uint32_t>(i),
                        static_cast<std::int32_t>(std::lround(1000 * std::sin(i * 0.01))),   // fake sensor
                        monotonic_ns()};
            if (!pipe.write_sample(s)) _exit(2);
            usleep(200);   // ~5 kHz
        }
        _exit(0);   // closing our write end tells the reader "no more data"
    }

    // ---- parent = consumer ----
    pipe.use_as_reader();
    LatencyStats stats;
    std::uint32_t expected = 0, out_of_order = 0;
    while (auto s = pipe.read_sample()) {
        double us = (monotonic_ns() - s->sent_ns) / 1000.0;
        stats.record(us, false);
        if (s->sequence != expected) ++out_of_order;
        expected = s->sequence + 1;
    }
    int status = 0;
    waitpid(pid, &status, 0);

    std::printf("IPC over POSIX pipe: producer pid %d -> consumer pid %d\n", pid, getpid());
    std::printf("received %zu/%d samples, out-of-order: %u, producer exit code: %d\n", stats.count(), count,
                out_of_order, WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    std::printf("transfer latency us: min %.1f  avg %.1f  p99 %.1f  max %.1f\n", stats.min(), stats.avg(),
                stats.percentile(99), stats.max());
    return (stats.count() == static_cast<std::size_t>(count) && out_of_order == 0) ? 0 : 1;
}
