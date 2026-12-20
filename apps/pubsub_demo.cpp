// pubsub_demo: a DDS-inspired publish-subscribe example.
// A "navigation" thread publishes positions; a display subscribes by callback,
// a logger polls with take(), and a late joiner shows the history QoS.
#include <chrono>
#include <cstdio>
#include <thread>

#include "rtlab/topic_bus.hpp"

using namespace rtlab;

struct Position {
    int seq;
    double lat, lon, alt_m;
};

int main() {
    TopicBus bus;
    QoS keep_last_5{5};

    // Subscriber 1: callback style (reacts immediately to every sample)
    int displayed = 0;
    auto display = bus.create_subscriber<Position>("nav/position", keep_last_5,
                                                   [&](const Position& p) { ++displayed; (void)p; });

    // Subscriber 2: polling style with depth 3 (only the newest 3 are kept)
    auto logger = bus.create_subscriber<Position>("nav/position", QoS{3});

    auto pub = bus.create_publisher<Position>("nav/position", keep_last_5);
    std::thread nav([&] {
        for (int i = 1; i <= 10; ++i) {
            pub.write({i, 32.0114 + i * 1e-4, 34.8867, 1500.0 + i * 10});
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    nav.join();

    std::printf("published 10 samples on topic 'nav/position'\n");
    std::printf("display (callback, depth 5) received %d samples\n", displayed);
    std::printf("logger (poll, depth 3) kept %zu samples:", logger->pending());
    while (auto p = logger->take()) std::printf(" #%d", p->seq);
    std::printf("\n");

    // Late joiner: subscribes AFTER publishing finished and still gets the topic's last 5.
    auto late = bus.create_subscriber<Position>("nav/position", keep_last_5);
    std::printf("late joiner got %zu historical samples:", late->pending());
    while (auto p = late->take()) std::printf(" #%d", p->seq);
    std::printf("\n");

    // Type safety: the same topic name can't be reused with a different type.
    try {
        bus.create_publisher<int>("nav/position");
    } catch (const std::logic_error& e) {
        std::printf("type check: %s\n", e.what());
    }
    return 0;
}
