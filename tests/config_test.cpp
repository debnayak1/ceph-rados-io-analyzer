#include "config.hpp"
#include "metrics.hpp"
#include "pattern.hpp"
#include "workload.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL " << message << "\n";
    ++g_failures;
  }
}

std::vector<char*> arg_list(std::vector<std::string>& storage) {
  std::vector<char*> args;
  args.reserve(storage.size());
  for (std::string& item : storage) {
    args.push_back(item.data());
  }
  return args;
}

void test_parse_size() {
  expect(analyzer::parse_size("4096") == 4096, "plain bytes");
  expect(analyzer::parse_size("4K") == 4096, "4K");
  expect(analyzer::parse_size("4k") == 4096, "4k");
  expect(analyzer::parse_size("1M") == 1024ull * 1024ull, "1M");
  expect(analyzer::parse_size("1MiB") == 1024ull * 1024ull, "1MiB");
  expect(analyzer::parse_size("2G") == 2ull * 1024ull * 1024ull * 1024ull, "2G");

  bool threw = false;
  try {
    analyzer::parse_size("0");
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  expect(threw, "zero size is rejected");

  threw = false;
  try {
    analyzer::parse_size("12x");
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  expect(threw, "bad suffix is rejected");
}

void test_client_name() {
  expect(analyzer::full_client_name("") == "", "empty client");
  expect(analyzer::full_client_name("admin") == "client.admin", "short id");
  expect(analyzer::full_client_name("client.admin") == "client.admin",
         "full name");
}

void test_pattern() {
  const std::string bytes = analyzer::make_pattern(8, 0x10);
  expect(bytes.size() == 8, "pattern length");
  expect(bytes == analyzer::make_pattern(8, 0x10), "pattern is stable");
  expect(bytes != analyzer::make_pattern(8, 0x11), "tag changes the bytes");
}

void test_parse_args() {
  std::vector<std::string> storage = {
      "rados-io-analyzer", "smoke", "--pool", "bench", "--object-size", "4K",
      "--name", "admin"};
  std::vector<char*> args = arg_list(storage);
  const analyzer::ParseResult parsed =
      analyzer::parse_args(static_cast<int>(args.size()), args.data());
  expect(parsed.kind == analyzer::ParseResult::Kind::Ok, "smoke parses");
  expect(parsed.config.pool == "bench", "pool");
  expect(parsed.config.object_size == 4096, "object size");
  expect(parsed.config.update_size == 256, "default update size");
  expect(parsed.config.command == "smoke", "command");
  expect(analyzer::smoke_object_name(parsed.config) == "rados-io-analyzer.smoke",
         "default object name");

  std::vector<std::string> missing = {"rados-io-analyzer", "smoke"};
  std::vector<char*> missing_args = arg_list(missing);
  const analyzer::ParseResult missing_pool =
      analyzer::parse_args(static_cast<int>(missing_args.size()), missing_args.data());
  expect(missing_pool.kind == analyzer::ParseResult::Kind::Error, "pool required");

  std::vector<std::string> help = {"rados-io-analyzer", "--help"};
  std::vector<char*> help_args = arg_list(help);
  const analyzer::ParseResult help_result =
      analyzer::parse_args(static_cast<int>(help_args.size()), help_args.data());
  expect(help_result.kind == analyzer::ParseResult::Kind::Help, "help");

  std::vector<std::string> huge_update = {
      "rados-io-analyzer", "cleanup", "--pool=bench", "--update-size=8K",
      "--object-size=4K"};
  std::vector<char*> huge_args = arg_list(huge_update);
  const analyzer::ParseResult huge =
      analyzer::parse_args(static_cast<int>(huge_args.size()), huge_args.data());
  expect(huge.kind == analyzer::ParseResult::Kind::Error,
         "update size larger than object");

  std::vector<std::string> empty_prefix = {
      "rados-io-analyzer", "cleanup", "--pool", "bench", "--prefix", ""};
  std::vector<char*> prefix_args = arg_list(empty_prefix);
  const analyzer::ParseResult prefix =
      analyzer::parse_args(static_cast<int>(prefix_args.size()), prefix_args.data());
  expect(prefix.kind == analyzer::ParseResult::Kind::Error, "empty prefix");
}

void test_bench_config() {
  std::vector<std::string> storage = {
      "rados-io-analyzer", "bench", "--pool", "bench", "--object-size", "8K",
      "--io-size", "4K", "--threads", "2", "--iodepth", "4", "--objects", "1K",
      "--runtime", "5", "--warmup", "0", "--op", "read"};
  std::vector<char*> args = arg_list(storage);
  const analyzer::ParseResult parsed =
      analyzer::parse_args(static_cast<int>(args.size()), args.data());
  expect(parsed.kind == analyzer::ParseResult::Kind::Ok, "bench parses");
  expect(parsed.config.object_size == 8192, "bench object size");
  expect(parsed.config.io_size == 4096, "bench io size");
  expect(parsed.config.threads == 2, "threads");
  expect(parsed.config.iodepth == 4, "iodepth");
  expect(parsed.config.objects == 1024, "objects");
  expect(parsed.config.runtime_sec == 5, "runtime");
  expect(parsed.config.warmup_sec == 0, "warmup");
  expect(parsed.config.op == "read", "op");

  std::vector<std::string> defaults = {"rados-io-analyzer", "bench", "--pool", "bench"};
  std::vector<char*> default_args = arg_list(defaults);
  const analyzer::ParseResult fallback =
      analyzer::parse_args(static_cast<int>(default_args.size()), default_args.data());
  expect(fallback.kind == analyzer::ParseResult::Kind::Ok, "bench defaults");
  expect(fallback.config.io_size == 4096, "io size defaults to object size");
  expect(fallback.config.threads == 4, "default threads");
  expect(fallback.config.iodepth == 16, "default iodepth");

  std::vector<std::string> misaligned = {
      "rados-io-analyzer", "bench", "--pool", "bench", "--object-size", "6K",
      "--io-size", "4K"};
  std::vector<char*> misaligned_args = arg_list(misaligned);
  const analyzer::ParseResult bad =
      analyzer::parse_args(static_cast<int>(misaligned_args.size()), misaligned_args.data());
  expect(bad.kind == analyzer::ParseResult::Kind::Error, "unaligned io size");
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

void test_sequential_layout() {
  const analyzer::IoLocation first =
      analyzer::sequential_location(0, 0, 1, 2, 4096, 4096);
  const analyzer::IoLocation second =
      analyzer::sequential_location(0, 1, 1, 2, 4096, 4096);
  const analyzer::IoLocation wrapped =
      analyzer::sequential_location(0, 2, 1, 2, 4096, 4096);
  expect(first.object_index == 0 && first.offset == 0, "first object");
  expect(second.object_index == 1 && second.offset == 0, "second object");
  expect(wrapped.object_index == 0 && wrapped.offset == 0, "wrap objects");

  const analyzer::IoLocation stripe =
      analyzer::sequential_location(1, 1, 2, 1, 4096, 1024);
  expect(stripe.object_index == 0 && stripe.offset == 3072, "striped offset");
  expect(analyzer::bench_object_name("bench", 7) == "bench.00000007", "object name");
}

}  // namespace

int main() {
  test_parse_size();
  test_client_name();
  test_pattern();
  test_parse_args();
  test_bench_config();
  test_histogram();
  test_sequential_layout();
  if (g_failures != 0) {
    std::cerr << g_failures << " failure(s)\n";
    return 1;
  }
  std::cout << "config_test passed\n";
  return 0;
}
