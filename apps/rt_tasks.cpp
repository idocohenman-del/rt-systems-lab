// rt_tasks: runs three periodic tasks at different rates and priorities,
// then prints a latency / jitter / deadline-miss table.
//
// Rate-monotonic rule of thumb: the task with the SHORTEST period gets the
// HIGHEST priority. That's how the priorities below were chosen.
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <sys/mman.h>
#include <vector>

#include "rtlab/periodic_task.hpp"

using namespace rtlab;

// A bit of fake "work" so each job takes a measurable amount of CPU time.
static void busy_work(int loops) {
    volatile double x = 0;
    for (int i = 0; i < loops; ++i) x = x + i * 0.5;
}

int main(int argc, char** argv) {
    int seconds = (argc > 1) ? std::atoi(argv[1]) : 2;

    // Lock all memory into RAM so a page fault (disk access) can't stall a task.
    // Needs privileges; if refused we carry on and just say so.
    bool locked = mlockall(MCL_CURRENT | MCL_FUTURE) == 0;

    std::vector<TaskConfig> cfgs = {
        {"sensor_1kHz", 1000, 0, 80, seconds * 1000},     // 1 ms period, highest priority
        {"control_200Hz", 5000, 0, 60, seconds * 200},    // 5 ms
        {"telemetry_50Hz", 20000, 0, 40, seconds * 50},   // 20 ms, lowest priority
    };
    std::vector<int> work = {2000, 20000, 60000};

    std::vector<std::unique_ptr<PeriodicTask>> tasks;
    for (std::size_t i = 0; i < cfgs.size(); ++i) {
        int loops = work[i];
        tasks.push_back(std::make_unique<PeriodicTask>(cfgs[i], [loops] { busy_work(loops); }));
    }
    for (auto& t : tasks) t->start();
    for (auto& t : tasks) t->join();

    bool all_rt = true;
    for (auto& t : tasks) all_rt = all_rt && t->realtime();

    std::printf("Scheduling: %s\n", all_rt ? "SCHED_FIFO (real-time priorities active)"
                                           : "SCHED_OTHER fallback - SCHED_FIFO not permitted "
                                             "(run as root or grant CAP_SYS_NICE for real-time priorities)");
    std::printf("Memory lock (mlockall): %s\n\n", locked ? "yes" : "no (not permitted)");
    std::printf("Wake-up latency in microseconds (how late each task woke vs. its release time)\n");
    std::printf("%-16s %7s %4s %7s %7s %7s %8s %8s %7s\n", "task", "period", "prio", "min", "avg",
                "p99", "max", "jitter", "misses");
    for (auto& t : tasks) {
        const auto& s = t->stats();
        std::printf("%-16s %5ldus %4d %7.1f %7.1f %7.1f %8.1f %8.1f %3zu/%zu\n", t->config().name.c_str(),
                    t->config().period_us, t->config().priority, s.min(), s.avg(), s.percentile(99), s.max(),
                    s.jitter(), s.misses(), s.count());
    }
    return 0;
}
