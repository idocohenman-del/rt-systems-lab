// periodic_task.hpp
// A PeriodicTask is a POSIX thread that wakes up every `period`, does a small
// job, and measures how accurately it kept its schedule.
//
// The key real-time idea: we sleep until an ABSOLUTE time (next_release),
// not "sleep 10 ms". Relative sleeps drift, because the time spent working
// is added on top every cycle. Absolute sleeps keep a fixed rhythm.
#pragma once

#include <atomic>
#include <functional>
#include <pthread.h>
#include <string>

#include "rtlab/latency_stats.hpp"

namespace rtlab {

struct TaskConfig {
    std::string name;
    long period_us = 10000;      // how often the task runs
    long deadline_us = 0;        // 0 = deadline equals period
    int priority = 10;           // 1..99 for SCHED_FIFO; higher = more urgent
    int iterations = 200;        // how many cycles to run
};

class PeriodicTask {
public:
    using Job = std::function<void()>;

    PeriodicTask(TaskConfig cfg, Job job);
    ~PeriodicTask();

    PeriodicTask(const PeriodicTask&) = delete;             // threads are not copyable
    PeriodicTask& operator=(const PeriodicTask&) = delete;

    // Start the thread. Tries SCHED_FIFO at cfg.priority; if the OS refuses
    // (needs root or CAP_SYS_NICE), falls back to normal scheduling.
    void start();
    void join();

    const TaskConfig& config() const { return cfg_; }
    const LatencyStats& stats() const { return stats_; }
    bool realtime() const { return realtime_; }   // true if SCHED_FIFO was granted

private:
    static void* thread_entry(void* self);   // pthread needs a plain function
    void run();                              // the periodic loop

    TaskConfig cfg_;
    Job job_;
    LatencyStats stats_;
    pthread_t thread_{};
    bool started_ = false;
    bool realtime_ = false;
};

// Helpers for working with struct timespec (seconds + nanoseconds).
void timespec_add_us(timespec& t, long us);
double timespec_diff_us(const timespec& later, const timespec& earlier);

}  // namespace rtlab
