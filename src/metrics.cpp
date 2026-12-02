#include "metrics.hpp"

#include <cmath>
#include <limits>

namespace analyzer {
namespace {

int bucket_for(std::uint64_t nanoseconds) {
  if (nanoseconds <= 1) {
    return 0;
  }
  int index = 0;
  std::uint64_t value = nanoseconds;
  while (value > 1) {
    value >>= 1;
    ++index;
  }
  if (index >= LatencyHistogram::k_buckets) {
    return LatencyHistogram::k_buckets - 1;
  }
  return index;
}

std::uint64_t bucket_upper(int index) {
  if (index >= 63) {
    return std::numeric_limits<std::uint64_t>::max();
  }
  return (std::uint64_t{1} << (index + 1)) - 1;
}

}  // namespace

void LatencyHistogram::add(std::uint64_t nanoseconds) {
  const int index = bucket_for(nanoseconds);
  ++counts_[index];
  ++samples_;
  sum_ns_ += static_cast<double>(nanoseconds);
  if (samples_ == 1 || nanoseconds < min_ns_) {
    min_ns_ = nanoseconds;
  }
  if (nanoseconds > max_ns_) {
    max_ns_ = nanoseconds;
  }
}

void LatencyHistogram::merge(const LatencyHistogram& other) {
  if (other.samples_ == 0) {
    return;
  }
  if (samples_ == 0) {
    *this = other;
    return;
  }
  for (int i = 0; i < k_buckets; ++i) {
    counts_[i] += other.counts_[i];
  }
  samples_ += other.samples_;
  sum_ns_ += other.sum_ns_;
  if (other.min_ns_ < min_ns_) {
    min_ns_ = other.min_ns_;
  }
  if (other.max_ns_ > max_ns_) {
    max_ns_ = other.max_ns_;
  }
}

double LatencyHistogram::mean_ns() const {
  if (samples_ == 0) {
    return 0;
  }
  return sum_ns_ / static_cast<double>(samples_);
}

std::uint64_t LatencyHistogram::percentile_ns(double fraction) const {
  if (samples_ == 0) {
    return 0;
  }
  if (fraction < 0) {
    fraction = 0;
  }
  if (fraction > 1) {
    fraction = 1;
  }
  std::uint64_t target = static_cast<std::uint64_t>(
      std::ceil(fraction * static_cast<double>(samples_)));
  if (target == 0) {
    target = 1;
  }
  std::uint64_t cumulative = 0;
  for (int i = 0; i < k_buckets; ++i) {
    cumulative += counts_[i];
    if (cumulative >= target) {
      return bucket_upper(i);
    }
  }
  return max_ns_;
}

}  // namespace analyzer
