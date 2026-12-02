#pragma once

#include <cstdint>

namespace analyzer {

class LatencyHistogram {
 public:
  static constexpr int k_buckets = 64;

  void add(std::uint64_t nanoseconds);
  void merge(const LatencyHistogram& other);

  std::uint64_t samples() const { return samples_; }
  std::uint64_t min_ns() const { return samples_ == 0 ? 0 : min_ns_; }
  std::uint64_t max_ns() const { return max_ns_; }
  double mean_ns() const;
  std::uint64_t percentile_ns(double fraction) const;

 private:
  std::uint64_t counts_[k_buckets]{};
  std::uint64_t samples_{0};
  double sum_ns_{0};
  std::uint64_t min_ns_{0};
  std::uint64_t max_ns_{0};
};

}  // namespace analyzer
