// latency_stats.hpp
// Collects timing samples (in microseconds) for one periodic task and
// summarises them: min / avg / max / p99, plus how many deadlines were missed.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rtlab {

class LatencyStats {
public:
    // Record one wake-up. `latency_us` = how late the thread woke up compared
    // to when it was supposed to. `missed` = the job finished after its deadline.
    void record(double latency_us, bool missed);

    std::size_t count() const { return samples_.size(); }
    std::size_t misses() const { return misses_; }
    double min() const;
    double max() const;
    double avg() const;
    // Percentile, e.g. percentile(99) = the value 99% of samples are below.
    double percentile(double p) const;
    // Jitter here = max latency - min latency (how much the timing wobbles).
    double jitter() const { return max() - min(); }

private:
    std::vector<double> samples_;
    std::size_t misses_ = 0;
};

}  // namespace rtlab
