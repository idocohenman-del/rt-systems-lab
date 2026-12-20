#include "rtlab/periodic_task.hpp"

#include <cerrno>
#include <cstring>
#include <ctime>
#include <stdexcept>

namespace rtlab {

constexpr std::size_t kStackSize = 256 * 1024;

void timespec_add_us(timespec& t, long us) {
    t.tv_sec += us / 1000000;
    t.tv_nsec += (us % 1000000) * 1000;
    if (t.tv_nsec >= 1000000000L) {   // carry nanoseconds into seconds
        t.tv_nsec -= 1000000000L;
        t.tv_sec += 1;
    }
}

double timespec_diff_us(const timespec& later, const timespec& earlier) {
    return (later.tv_sec - earlier.tv_sec) * 1e6 + (later.tv_nsec - earlier.tv_nsec) / 1e3;
}

PeriodicTask::PeriodicTask(TaskConfig cfg, Job job) : cfg_(std::move(cfg)), job_(std::move(job)) {
    if (cfg_.deadline_us <= 0) cfg_.deadline_us = cfg_.period_us;
}

PeriodicTask::~PeriodicTask() { join(); }

void PeriodicTask::start() {
    // 1) Try to create the thread with an explicit real-time policy.
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);  // use OUR policy, not the parent's
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    sched_param param{};
    param.sched_priority = cfg_.priority;
    pthread_attr_setschedparam(&attr, &param);
    // A small, fixed stack (256 KiB instead of the default 8 MiB). Real-time code
    // sizes its memory up front; it also keeps us inside the locked-memory limit
    // when mlockall() is active.
    pthread_attr_setstacksize(&attr, kStackSize);

    int rc = pthread_create(&thread_, &attr, &PeriodicTask::thread_entry, this);
    pthread_attr_destroy(&attr);

    if (rc == 0) {
        realtime_ = true;
    } else if (rc == EPERM) {
        // 2) Not allowed (not root / no CAP_SYS_NICE): fall back to normal scheduling.
        realtime_ = false;
        pthread_attr_t plain;
        pthread_attr_init(&plain);
        pthread_attr_setstacksize(&plain, kStackSize);
        rc = pthread_create(&thread_, &plain, &PeriodicTask::thread_entry, this);
        pthread_attr_destroy(&plain);
    }
    if (rc != 0) throw std::runtime_error("pthread_create failed: " + std::string(std::strerror(rc)));
    started_ = true;
}

void PeriodicTask::join() {
    if (started_) {
        pthread_join(thread_, nullptr);
        started_ = false;
    }
}

void* PeriodicTask::thread_entry(void* self) {
    static_cast<PeriodicTask*>(self)->run();
    return nullptr;
}

void PeriodicTask::run() {
    // CLOCK_MONOTONIC never jumps (unlike wall-clock time), which is what timing needs.
    timespec next_release{};
    clock_gettime(CLOCK_MONOTONIC, &next_release);
    timespec_add_us(next_release, cfg_.period_us);   // first release one period from now

    for (int i = 0; i < cfg_.iterations; ++i) {
        // Sleep until the ABSOLUTE release time. Retry if a signal interrupts us.
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_release, nullptr) == EINTR) {
        }

        timespec woke{};
        clock_gettime(CLOCK_MONOTONIC, &woke);
        double latency_us = timespec_diff_us(woke, next_release);   // how late we woke up

        if (job_) job_();   // the actual work of this cycle

        timespec done{};
        clock_gettime(CLOCK_MONOTONIC, &done);
        double response_us = timespec_diff_us(done, next_release);  // release -> finished
        stats_.record(latency_us, response_us > cfg_.deadline_us);

        timespec_add_us(next_release, cfg_.period_us);   // schedule the next cycle
    }
}

}  // namespace rtlab
