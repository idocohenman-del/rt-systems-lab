// Unit tests for every module of the lab.
#include <atomic>
#include <cstring>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

#include "mini_test.hpp"
#include "rtlab/ipc_pipe.hpp"
#include "rtlab/latency_stats.hpp"
#include "rtlab/periodic_task.hpp"
#include "rtlab/tcp.hpp"
#include "rtlab/telemetry.hpp"
#include "rtlab/topic_bus.hpp"

using namespace rtlab;

// ---------- LatencyStats ----------
TEST(stats_min_avg_max) {
    LatencyStats s;
    for (int v : {5, 1, 3, 2, 4}) s.record(v, false);
    CHECK(s.count() == 5);
    CHECK_NEAR(s.min(), 1.0, 1e-9);
    CHECK_NEAR(s.max(), 5.0, 1e-9);
    CHECK_NEAR(s.avg(), 3.0, 1e-9);
    CHECK_NEAR(s.jitter(), 4.0, 1e-9);
}

TEST(stats_percentile_nearest_rank) {
    LatencyStats s;
    for (int i = 1; i <= 100; ++i) s.record(i, false);
    CHECK_NEAR(s.percentile(99), 99.0, 1e-9);
    CHECK_NEAR(s.percentile(50), 50.0, 1e-9);
    CHECK_NEAR(s.percentile(100), 100.0, 1e-9);
}

TEST(stats_counts_misses_and_handles_empty) {
    LatencyStats s;
    CHECK_NEAR(s.avg(), 0.0, 1e-9);
    s.record(1, true);
    s.record(1, false);
    s.record(1, true);
    CHECK(s.misses() == 2);
}

// ---------- timespec helpers ----------
TEST(timespec_add_carries_into_seconds) {
    timespec t{1, 999'500'000};   // 1.9995 s
    timespec_add_us(t, 1000);     // + 1 ms
    CHECK(t.tv_sec == 2);
    CHECK(t.tv_nsec == 500'000);
}

TEST(timespec_diff_in_microseconds) {
    timespec a{10, 0}, b{9, 999'000'000};
    CHECK_NEAR(timespec_diff_us(a, b), 1000.0, 1e-6);
}

// ---------- PeriodicTask ----------
TEST(periodic_task_runs_every_iteration) {
    std::atomic<int> runs{0};
    PeriodicTask t({"test", 2000, 0, 50, 25}, [&] { ++runs; });
    t.start();
    t.join();
    CHECK(runs == 25);
    CHECK(t.stats().count() == 25);
    CHECK(t.stats().min() >= 0.0);   // we never wake up BEFORE the release time
}

TEST(periodic_task_keeps_its_rhythm) {
    // 50 cycles of 2 ms should take ~100 ms total; absolute sleeps don't drift.
    timespec start{}, end{};
    clock_gettime(CLOCK_MONOTONIC, &start);
    PeriodicTask t({"rhythm", 2000, 0, 50, 50}, [] { usleep(300); });
    t.start();
    t.join();
    clock_gettime(CLOCK_MONOTONIC, &end);
    double ms = timespec_diff_us(end, start) / 1000.0;
    CHECK(ms >= 100.0);
    CHECK(ms < 140.0);
}

TEST(periodic_task_detects_deadline_miss) {
    // Job takes ~3 ms but the deadline is 1 ms -> every cycle misses.
    PeriodicTask t({"slow", 5000, 1000, 50, 5}, [] { usleep(3000); });
    t.start();
    t.join();
    CHECK(t.stats().misses() == 5);
}

// ---------- Telemetry framing ----------
TEST(header_roundtrip) {
    FrameHeader h;
    h.type = FrameType::Telemetry;
    h.sequence = 0xA1B2C3D4;
    h.timestamp_us = 0x0000123456789ABCULL;
    h.payload_len = 7;
    std::uint8_t buf[kHeaderSize];
    encode_header(h, buf);
    auto d = decode_header(buf);
    CHECK(d.has_value());
    CHECK(d->sequence == h.sequence);
    CHECK(d->timestamp_us == h.timestamp_us);
    CHECK(d->payload_len == 7);
    CHECK(d->type == FrameType::Telemetry);
}

TEST(header_is_big_endian_on_the_wire) {
    FrameHeader h;
    h.sequence = 0x01020304;
    std::uint8_t buf[kHeaderSize];
    encode_header(h, buf);
    CHECK(buf[0] == 0x1D && buf[1] == 0x0C);   // magic, most significant byte first
    CHECK(buf[4] == 0x01 && buf[5] == 0x02 && buf[6] == 0x03 && buf[7] == 0x04);
}

TEST(header_rejects_bad_magic) {
    std::uint8_t buf[kHeaderSize] = {};
    encode_header(FrameHeader{}, buf);
    buf[0] = 0xFF;
    CHECK(!decode_header(buf).has_value());
}

TEST(reading_roundtrip_with_negative_value) {
    SensorReading r{42, -12345, 3};
    auto d = decode_reading(encode_reading(r));
    CHECK(d.has_value());
    CHECK(d->sensor_id == 42);
    CHECK(d->value_milli == -12345);
    CHECK(d->status == 3);
    CHECK(!decode_reading({1, 2, 3}).has_value());   // wrong size
}

// ---------- TCP/IP ----------
TEST(tcp_frames_and_acks_over_loopback) {
    TcpServer server(0);   // OS picks a free port
    std::atomic<int> server_got{0};
    std::thread srv([&] {
        Socket c = server.accept_client();
        while (auto f = c.read_frame()) {
            auto r = decode_reading(f->second);
            if (r && r->sensor_id == 9) ++server_got;
            c.write_all(make_ack_frame(f->first.sequence, 0));
        }
    });

    {
        Socket s = TcpClient::connect_to("127.0.0.1", server.port());
        for (std::uint32_t i = 0; i < 20; ++i) {
            CHECK(s.write_all(make_telemetry_frame(i, 1000 + i, {9, static_cast<int>(i), 0})));
            auto ack = s.read_frame();
            CHECK(ack.has_value() && ack->first.type == FrameType::Ack && ack->first.sequence == i);
        }
    }   // client socket closes here -> server loop ends
    srv.join();
    CHECK(server_got == 20);
}

TEST(tcp_reassembles_split_frames) {
    // Send one frame in 3 tiny pieces: read_exact must still rebuild it.
    TcpServer server(0);
    std::atomic<bool> ok{false};
    std::thread srv([&] {
        Socket c = server.accept_client();
        auto f = c.read_frame();
        ok = f && f->first.sequence == 77 && decode_reading(f->second)->value_milli == 555;
    });
    Socket s = TcpClient::connect_to("127.0.0.1", server.port());
    auto frame = make_telemetry_frame(77, 0, {1, 555, 0});
    std::vector<std::uint8_t> a(frame.begin(), frame.begin() + 5), b(frame.begin() + 5, frame.begin() + 17),
        c(frame.begin() + 17, frame.end());
    s.write_all(a);
    usleep(2000);
    s.write_all(b);
    usleep(2000);
    s.write_all(c);
    srv.join();
    CHECK(ok);
}

// ---------- IPC ----------
TEST(pipe_between_processes) {
    Pipe p;
    pid_t pid = fork();
    if (pid == 0) {
        p.use_as_writer();
        for (std::uint32_t i = 0; i < 100; ++i) p.write_sample({i, static_cast<int>(i) * 2, monotonic_ns()});
        _exit(0);
    }
    p.use_as_reader();
    std::uint32_t n = 0;
    bool in_order = true;
    while (auto s = p.read_sample()) {
        if (s->sequence != n || s->value_milli != static_cast<int>(n) * 2) in_order = false;
        ++n;
    }
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK(n == 100);
    CHECK(in_order);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

// ---------- DDS-inspired pub/sub ----------
TEST(pubsub_delivers_to_all_subscribers) {
    TopicBus bus;
    int a = 0, b = 0;
    auto s1 = bus.create_subscriber<int>("t", QoS{10}, [&](const int&) { ++a; });
    auto s2 = bus.create_subscriber<int>("t", QoS{10}, [&](const int&) { ++b; });
    auto pub = bus.create_publisher<int>("t", QoS{10});
    for (int i = 0; i < 4; ++i) pub.write(i);
    CHECK(a == 4 && b == 4);
    CHECK(bus.topic<int>("t")->subscriber_count() == 2);
}

TEST(pubsub_history_depth_keeps_last_n) {
    TopicBus bus;
    auto sub = bus.create_subscriber<int>("t", QoS{3});
    auto pub = bus.create_publisher<int>("t");
    for (int i = 1; i <= 10; ++i) pub.write(i);
    CHECK(sub->pending() == 3);
    CHECK(*sub->take() == 8);
    CHECK(*sub->take() == 9);
    CHECK(*sub->take() == 10);
    CHECK(!sub->take().has_value());
}

TEST(pubsub_late_joiner_gets_history) {
    TopicBus bus;
    auto pub = bus.create_publisher<int>("t", QoS{2});
    for (int i = 1; i <= 5; ++i) pub.write(i);
    auto late = bus.create_subscriber<int>("t", QoS{5});
    CHECK(late->pending() == 2);   // the topic only kept the last 2
    CHECK(*late->take() == 4);
}

TEST(pubsub_rejects_wrong_type) {
    TopicBus bus;
    bus.create_publisher<int>("t");
    bool threw = false;
    try {
        bus.create_publisher<double>("t");
    } catch (const std::logic_error&) {
        threw = true;
    }
    CHECK(threw);
}

int main() { return mini_test::run_all(); }
