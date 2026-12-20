#include "rtlab/latency_stats.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace rtlab {

void LatencyStats::record(double latency_us, bool missed) {
    samples_.push_back(latency_us);
    if (missed) ++misses_;
}

double LatencyStats::min() const {
    return samples_.empty() ? 0.0 : *std::min_element(samples_.begin(), samples_.end());
}

double LatencyStats::max() const {
    return samples_.empty() ? 0.0 : *std::max_element(samples_.begin(), samples_.end());
}

double LatencyStats::avg() const {
    if (samples_.empty()) return 0.0;
    return std::accumulate(samples_.begin(), samples_.end(), 0.0) / samples_.size();
}

double LatencyStats::percentile(double p) const {
    if (samples_.empty()) return 0.0;
    std::vector<double> sorted = samples_;   // copy: we don't want to reorder the original
    std::sort(sorted.begin(), sorted.end());
    // "Nearest rank" method: rank = ceil(p/100 * N), 1-based.
    auto rank = static_cast<std::size_t>(std::ceil(p / 100.0 * sorted.size()));
    if (rank == 0) rank = 1;
    return sorted[std::min(rank, sorted.size()) - 1];
}

}  // namespace rtlab
