#include "reporter.h"

#include "workload.h"

#include <cstdint>
#include <iomanip>
#include <limits>
#include <ostream>
#include <sstream>

namespace analyzer {
namespace {

double ns_to_us(double nanoseconds) { return nanoseconds / 1000.0; }

}  // namespace

BenchReport make_bench_report(std::uint64_t ops, std::uint64_t io_size, double elapsed_s) {
  BenchReport report;
  report.ops = ops;
  report.elapsed_s = elapsed_s;
  if (ops == 0 || io_size > std::numeric_limits<std::uint64_t>::max() / ops) {
    report.bytes = 0;
  } else {
    report.bytes = ops * io_size;
  }
  if (elapsed_s > 0) {
    report.iops = static_cast<double>(ops) / elapsed_s;
    report.mib_s = static_cast<double>(report.bytes) / (1024.0 * 1024.0) / elapsed_s;
  }
  return report;
}

void write_bench_report(std::ostream& out, const Config& config,
                        const LatencyHistogram& histogram, const BenchReport& report) {
  out << "bench op=" << config.op << " pattern=seq"
      << " threads=" << config.threads << " iodepth=" << config.iodepth
      << " objects=" << config.objects << " object_size=" << config.object_size
      << " io_size=" << config.io_size << "\n";
  out << "warmup_s=" << config.warmup_sec << " runtime_s=" << config.runtime_sec << "\n";

  std::ostringstream rates;
  rates << std::fixed << "ops=" << report.ops << " bytes=" << report.bytes
        << " elapsed_s=" << std::setprecision(3) << report.elapsed_s
        << " iops=" << std::setprecision(1) << report.iops
        << " mib_s=" << std::setprecision(3) << report.mib_s;
  out << rates.str() << "\n";

  std::ostringstream latency;
  latency << std::fixed << std::setprecision(1)
          << "latency_us min=" << ns_to_us(static_cast<double>(histogram.min_ns()))
          << " mean=" << ns_to_us(histogram.mean_ns())
          << " p50=" << ns_to_us(static_cast<double>(histogram.percentile_ns(0.50)))
          << " p95=" << ns_to_us(static_cast<double>(histogram.percentile_ns(0.95)))
          << " p99=" << ns_to_us(static_cast<double>(histogram.percentile_ns(0.99)))
          << " max=" << ns_to_us(static_cast<double>(histogram.max_ns()));
  out << latency.str() << "\n";
}

}  // namespace analyzer
