// tcp_server: accepts one client, reads framed sensor telemetry, and replies
// to every frame with an ACK that echoes the sequence number.
// Usage: tcp_server [port]    (default 5555)
#include <cstdio>
#include <cstdlib>

#include "rtlab/ipc_pipe.hpp"   // monotonic_ns
#include "rtlab/tcp.hpp"

using namespace rtlab;

int main(int argc, char** argv) {
    auto port = static_cast<std::uint16_t>((argc > 1) ? std::atoi(argv[1]) : 5555);
    TcpServer server(port);
    std::printf("[server] listening on 127.0.0.1:%u\n", server.port());
    std::fflush(stdout);

    Socket client = server.accept_client();
    std::printf("[server] client connected\n");

    int frames = 0, bad = 0;
    while (auto frame = client.read_frame()) {
        auto& [hdr, payload] = *frame;
        if (hdr.type != FrameType::Telemetry) { ++bad; continue; }
        auto reading = decode_reading(payload);
        if (!reading) { ++bad; continue; }
        if (frames < 3 || hdr.sequence % 100 == 0)   // don't flood the console
            std::printf("[server] seq=%u sensor=%u value=%.3f status=%u\n", hdr.sequence, reading->sensor_id,
                        reading->value_milli / 1000.0, reading->status);
        client.write_all(make_ack_frame(hdr.sequence, static_cast<std::uint64_t>(monotonic_ns() / 1000)));
        ++frames;
    }
    std::printf("[server] client disconnected: %d frames ok, %d rejected\n", frames, bad);
    return 0;
}
