// tcp_client: sends framed sensor telemetry to tcp_server, waits for each
// ACK, and reports the round-trip time (send -> ack received).
// Usage: tcp_client [port] [count]
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "rtlab/ipc_pipe.hpp"   // monotonic_ns
#include "rtlab/latency_stats.hpp"
#include "rtlab/tcp.hpp"

using namespace rtlab;

int main(int argc, char** argv) {
    auto port = static_cast<std::uint16_t>((argc > 1) ? std::atoi(argv[1]) : 5555);
    int count = (argc > 2) ? std::atoi(argv[2]) : 500;

    Socket sock = TcpClient::connect_to("127.0.0.1", port);
    LatencyStats rtt;
    int acked = 0;

    for (int i = 0; i < count; ++i) {
        SensorReading r{7, static_cast<std::int32_t>(std::lround(21500 + 500 * std::sin(i * 0.05))), 0};
        auto t0 = monotonic_ns();
        if (!sock.write_all(make_telemetry_frame(i, t0 / 1000, r))) break;

        auto ack = sock.read_frame();
        if (!ack || ack->first.type != FrameType::Ack || ack->first.sequence != static_cast<std::uint32_t>(i)) {
            std::printf("[client] bad or missing ack for seq %d\n", i);
            return 1;
        }
        rtt.record((monotonic_ns() - t0) / 1000.0, false);
        ++acked;
    }
    std::printf("[client] sent %d frames, %d acknowledged\n", count, acked);
    std::printf("[client] round-trip us: min %.1f  avg %.1f  p99 %.1f  max %.1f\n", rtt.min(), rtt.avg(),
                rtt.percentile(99), rtt.max());
    return acked == count ? 0 : 1;
}
