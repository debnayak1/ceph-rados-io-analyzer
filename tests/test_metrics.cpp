#include "metrics.h"
#include "reporter.h"
#include "workload.h"

#include <iostream>
#include <sstream>
#include <string>

namespace {

int g_failures = 0;

void expect(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL " << message << "\n";
    ++g_failures;
  }
}

void test_histogram() {
  analyzer::LatencyHistogram histogram;
  histogram.add(1000);
  histogram.add(1000);
  histogram.add(5000);
  expect(histogram.samples() == 3, "sample count");
  expect(histogram.min_ns() == 1000, "min");
  expect(histogram.max_ns() == 5000, "max");
  expect(histogram.mean_ns() > 2333.0 && histogram.mean_ns() < 2334.0, "mean");
  expect(histogram.percentile_ns(0.50) == 1023, "p50 bucket");
  expect(histogram.percentile_ns(0.99) == 8191, "p99 bucket");

  analyzer::LatencyHistogram extra;
  extra.add(1000);
  histogram.merge(extra);
  expect(histogram.samples() == 4, "merged samples");
  expect(histogram.min_ns() == 1000, "merged min");

  analyzer::LatencyHistogram empty;
  expect(empty.percentile_ns(0.99) == 0, "empty percentile");
  expect(empty.mean_ns() == 0, "empty mean");
}

void test_report() {
  const analyzer::BenchReport report = analyzer::make_bench_report(1000, 4096, 2.0);
  expect(report.ops == 1000, "ops");
  expect(report.bytes == 1000ull * 4096ull, "bytes");
  expect(report.iops == 500.0, "iops");
  expect(report.mib_s > 1.95 && report.mib_s < 1.96, "mib/s");

  analyzer::Config config;
  config.op = "write";
  config.threads = 4;
  config.iodepth = 16;
  config.objects = 16;
  config.object_size = 4096;
  config.io_size = 4096;
  config.warmup_sec = 2;
  config.runtime_sec = 10;

  analyzer::LatencyHistogram histogram;
  histogram.add(1000);
  std::ostringstream out;
  analyzer::write_bench_report(out, config, histogram, report);
  const std::string text = out.str();
  expect(text.find("ops=1000") != std::string::npos, "report ops");
  expect(text.find("pattern=seq") != std::string::npos, "report pattern");
  expect(text.find("latency_us") != std::string::npos, "report latency");
}

}  // namespace

int main() {
  test_histogram();
  test_report();
  if (g_failures != 0) {
    std::cerr << g_failures << " failure(s)\n";
    return 1;
  }
  std::cout << "test_metrics passed\n";
  return 0;
}
