#pragma once

#include "metrics.h"

#include <cstdint>
#include <iosfwd>

namespace analyzer {

struct Config;

struct BenchReport {
  std::uint64_t ops{0};
  std::uint64_t bytes{0};
  double elapsed_s{0};
  double iops{0};
  double mib_s{0};
};

BenchReport make_bench_report(std::uint64_t ops, std::uint64_t io_size, double elapsed_s);
void write_bench_report(std::ostream& out, const Config& config,
                        const LatencyHistogram& histogram, const BenchReport& report);

}  // namespace analyzer
