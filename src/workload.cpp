#include "workload.h"

#include <cctype>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace analyzer {
namespace {

std::string lower_copy(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (unsigned char ch : text) {
    out.push_back(static_cast<char>(std::tolower(ch)));
  }
  return out;
}

std::uint64_t suffix_multiplier(std::string_view suffix) {
  const std::string normalized = lower_copy(suffix);
  if (normalized.empty()) {
    return 1;
  }
  if (normalized == "k" || normalized == "kb" || normalized == "kib") {
    return 1024ull;
  }
  if (normalized == "m" || normalized == "mb" || normalized == "mib") {
    return 1024ull * 1024ull;
  }
  if (normalized == "g" || normalized == "gb" || normalized == "gib") {
    return 1024ull * 1024ull * 1024ull;
  }
  throw std::invalid_argument("unknown size suffix '" + std::string(suffix) +
                              "'");
}

void finalize(Config& config) {
  if (config.command != "smoke" && config.command != "cleanup" &&
      config.command != "bench") {
    throw std::runtime_error(
        "command must be 'smoke', 'cleanup', or 'bench'. Run with --help.");
  }
  if (config.pool.empty()) {
    throw std::runtime_error("pool is required (--pool)");
  }
  if (config.cluster.empty()) {
    throw std::runtime_error("cluster name is empty");
  }
  if (config.prefix.empty()) {
    throw std::runtime_error("prefix is empty");
  }
  if (config.object_size == 0) {
    throw std::runtime_error("object size must be greater than 0");
  }

  constexpr std::uint64_t k_max_io =
      static_cast<std::uint64_t>(std::numeric_limits<unsigned>::max() / 2);
  if (config.object_size > k_max_io) {
    throw std::runtime_error("object size exceeds the librados write limit");
  }

  if (config.update_size == 0) {
    config.update_size = config.object_size < 256 ? config.object_size : 256;
  }
  if (config.update_size > config.object_size) {
    throw std::runtime_error("update size is larger than object size");
  }
  if (config.op != "read" && config.op != "write") {
    throw std::runtime_error("op must be 'read' or 'write'");
  }
  if (config.command != "bench") {
    return;
  }

  if (config.threads < 1 || config.threads > 1024) {
    throw std::runtime_error("threads must be from 1 to 1024");
  }
  if (config.iodepth < 1 || config.iodepth > 256) {
    throw std::runtime_error("iodepth must be from 1 to 256");
  }
  if (config.objects < 1 || config.objects > 1000000) {
    throw std::runtime_error("objects must be from 1 to 1000000");
  }
  if (config.runtime_sec < 1 || config.runtime_sec > 86400) {
    throw std::runtime_error("runtime must be from 1 to 86400 seconds");
  }
  if (config.warmup_sec > 86400) {
    throw std::runtime_error("warmup must be from 0 to 86400 seconds");
  }
  if (config.io_size == 0) {
    config.io_size = config.object_size;
  }
  if (config.io_size > config.object_size) {
    throw std::runtime_error("io size is larger than object size");
  }
  if (config.object_size % config.io_size != 0) {
    throw std::runtime_error("object size must be a multiple of io size");
  }

  const std::uint64_t inflight = config.threads * config.iodepth;
  constexpr std::uint64_t k_buffer_limit = 1024ull * 1024ull * 1024ull;
  if (inflight > 0 && config.io_size > k_buffer_limit / inflight) {
    throw std::runtime_error(
        "in-flight buffers exceed 1 GiB; lower --threads, --iodepth, or --io-size");
  }
  if (config.op == "read") {
    constexpr std::uint64_t k_prefill_limit = 2ull * 1024ull * 1024ull * 1024ull;
    if (config.object_size > k_prefill_limit / config.threads) {
      throw std::runtime_error(
          "read prefill buffers exceed 2 GiB; lower --threads or --object-size");
    }
  }
  const std::uint64_t blocks_per_object = config.object_size / config.io_size;
  if (blocks_per_object >
      std::numeric_limits<std::uint64_t>::max() / config.objects) {
    throw std::runtime_error("object address space is too large");
  }
}

}  // namespace

std::string usage() {
  return
      "Usage: rados-io-analyzer <smoke|cleanup|bench> [options]\n"
      "\n"
      "Commands:\n"
      "  smoke     Create, read, overwrite, and delete one object\n"
      "  cleanup   Delete pool objects whose names start with --prefix\n"
      "  bench     Sequential multithreaded read or write benchmark\n"
      "\n"
      "Options:\n"
      "  --pool NAME          Pool to use (required)\n"
      "  --conf PATH          ceph.conf. Default: librados search path\n"
      "  --cluster NAME       Cluster name (default: ceph)\n"
      "  --name NAME          Client id (admin) or full name (client.admin)\n"
      "  --keyring PATH       Keyring file\n"
      "  --mon-host HOSTS     Monitor addresses, comma-separated\n"
      "  --prefix PREFIX      Object name prefix (default: rados-io-analyzer)\n"
      "  --object NAME        Smoke object name (default: <prefix>.smoke)\n"
      "  --object-size SIZE   Bytes, or a K/M/G suffix (default: 4096)\n"
      "  --io-size SIZE       Bytes per benchmark I/O (default: object size)\n"
      "  --update-size SIZE   Smoke tail overwrite (default: min(256, object size))\n"
      "  --op read|write      Benchmark operation (default: write)\n"
      "  --threads N          Benchmark workers (default: 4)\n"
      "  --iodepth N          In-flight operations per worker (default: 16)\n"
      "  --objects N          Benchmark objects (default: 16)\n"
      "  --runtime SEC        Measured seconds after warmup (default: 10)\n"
      "  --warmup SEC         Unmeasured warmup seconds (default: 2)\n"
      "  -h, --help           Show this help\n";
}

std::uint64_t parse_size(std::string_view text) {
  if (text.empty()) {
    throw std::invalid_argument("empty size");
  }

  std::size_t index = 0;
  while (index < text.size() &&
         std::isdigit(static_cast<unsigned char>(text[index]))) {
    ++index;
  }
  if (index == 0) {
    throw std::invalid_argument("size must start with a number");
  }

  std::uint64_t value = 0;
  for (std::size_t i = 0; i < index; ++i) {
    const std::uint64_t digit = static_cast<unsigned char>(text[i] - '0');
    if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10ull) {
      throw std::invalid_argument("size overflows");
    }
    value = value * 10ull + digit;
  }

  const std::uint64_t multiplier = suffix_multiplier(text.substr(index));
  if (multiplier != 1 &&
      value > std::numeric_limits<std::uint64_t>::max() / multiplier) {
    throw std::invalid_argument("size overflows");
  }
  value *= multiplier;
  if (value == 0) {
    throw std::invalid_argument("size must be greater than 0");
  }
  return value;
}

std::uint64_t parse_u64(std::string_view text) {
  if (text.empty()) {
    throw std::invalid_argument("empty number");
  }
  std::uint64_t value = 0;
  for (unsigned char ch : text) {
    if (!std::isdigit(ch)) {
      throw std::invalid_argument("number must contain only digits");
    }
    const std::uint64_t digit = ch - '0';
    if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10ull) {
      throw std::invalid_argument("number overflows");
    }
    value = value * 10ull + digit;
  }
  return value;
}

std::string full_client_name(std::string_view name) {
  if (name.empty() || name.find('.') != std::string_view::npos) {
    return std::string(name);
  }
  return "client." + std::string(name);
}

std::string smoke_object_name(const Config& config) {
  if (!config.object.empty()) {
    return config.object;
  }
  return config.prefix + ".smoke";
}

ParseResult parse_args(int argc, char** argv) {
  try {
    Config config;
    bool update_size_set = false;
    std::vector<std::string> positionals;

    for (int i = 1; i < argc; ++i) {
      const std::string_view arg{argv[i]};
      auto take = [&](std::string_view flag) -> std::optional<std::string> {
        if (arg == flag) {
          if (i + 1 >= argc) {
            throw std::runtime_error(std::string(flag) + " needs a value");
          }
          return std::string(argv[++i]);
        }
        const std::string prefixed = std::string(flag) + "=";
        if (arg.size() >= prefixed.size() &&
            arg.substr(0, prefixed.size()) == prefixed) {
          return std::string(arg.substr(prefixed.size()));
        }
        return std::nullopt;
      };

      if (arg == "-h" || arg == "--help") {
        return ParseResult::help(usage());
      } else if (auto value = take("--pool")) {
        config.pool = *value;
      } else if (auto value = take("--conf")) {
        config.conf = *value;
      } else if (auto value = take("--cluster")) {
        config.cluster = *value;
      } else if (auto value = take("--name")) {
        config.client = *value;
      } else if (auto value = take("--keyring")) {
        config.keyring = *value;
      } else if (auto value = take("--mon-host")) {
        config.mon_host = *value;
      } else if (auto value = take("--prefix")) {
        config.prefix = *value;
      } else if (auto value = take("--object")) {
        config.object = *value;
      } else if (auto value = take("--object-size")) {
        config.object_size = parse_size(*value);
      } else if (auto value = take("--io-size")) {
        config.io_size = parse_size(*value);
      } else if (auto value = take("--op")) {
        config.op = *value;
      } else if (auto value = take("--threads")) {
        config.threads = parse_u64(*value);
      } else if (auto value = take("--iodepth")) {
        config.iodepth = parse_u64(*value);
      } else if (auto value = take("--objects")) {
        config.objects = parse_size(*value);
      } else if (auto value = take("--runtime")) {
        config.runtime_sec = parse_u64(*value);
      } else if (auto value = take("--warmup")) {
        config.warmup_sec = parse_u64(*value);
      } else if (auto value = take("--update-size")) {
        config.update_size = parse_size(*value);
        update_size_set = true;
      } else if (!arg.empty() && arg.front() == '-') {
        throw std::runtime_error("unknown option " + std::string(arg));
      } else {
        positionals.emplace_back(arg);
      }
    }

    if (positionals.size() != 1) {
      throw std::runtime_error(usage());
    }
    config.command = positionals[0];
    if (!update_size_set) {
      config.update_size = 0;
    }
    finalize(config);
    return ParseResult::ok(std::move(config));
  } catch (const std::exception& ex) {
    return ParseResult::error(ex.what());
  }
}

}  // namespace analyzer

#if defined(ANALYZER_WITH_RADOS)

#include "ceph_client.h"
#include "metrics.h"
#include "reporter.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace analyzer {
namespace {

constexpr std::uint8_t k_create_tag = 0xA5;
constexpr std::uint8_t k_update_tag = 0x5A;

class RemoveOnFailure {
 public:
  RemoveOnFailure(ObjectOps& ops, std::string oid) : ops_(&ops), oid_(std::move(oid)) {}

  ~RemoveOnFailure() {
    if (ops_ == nullptr) {
      return;
    }
    try {
      if (ops_->stat_size(oid_)) {
        ops_->remove(oid_);
      }
    } catch (const std::exception& ex) {
      std::cerr << "cleanup after failure failed: " << ex.what() << "\n";
    }
  }

  void dismiss() { ops_ = nullptr; }

  RemoveOnFailure(const RemoveOnFailure&) = delete;
  RemoveOnFailure& operator=(const RemoveOnFailure&) = delete;

 private:
  ObjectOps* ops_;
  std::string oid_;
};

}  // namespace

void run_smoke(ObjectOps& ops, const Config& config) {
  const std::string oid = smoke_object_name(config);
  const std::string created = make_pattern(config.object_size, k_create_tag);
  const std::string patch = make_pattern(config.update_size, k_update_tag);
  const std::uint64_t offset = config.object_size - config.update_size;

  RemoveOnFailure guard(ops, oid);

  std::cout << "create " << oid << " size=" << config.object_size << "\n";
  ops.write_full(oid, created);

  const auto created_size = ops.stat_size(oid);
  if (!created_size || *created_size != config.object_size) {
    throw std::runtime_error("stat after create returned an unexpected size");
  }

  const std::string read_back = ops.read(oid, config.object_size, 0);
  if (read_back != created) {
    throw std::runtime_error("read after create did not match the written bytes");
  }
  std::cout << "read   ok\n";

  std::cout << "update " << oid << " offset=" << offset
            << " length=" << config.update_size << "\n";
  ops.write_at(oid, patch, offset);

  std::string expected = created;
  std::copy(patch.begin(), patch.end(),
            expected.begin() + static_cast<std::ptrdiff_t>(offset));
  const std::string updated = ops.read(oid, config.object_size, 0);
  if (updated != expected) {
    throw std::runtime_error("read after update did not match the overwritten bytes");
  }
  std::cout << "read   ok\n";

  guard.dismiss();
  ops.remove(oid);
  if (ops.stat_size(oid)) {
    throw std::runtime_error("object still exists after delete");
  }
  std::cout << "delete ok\n";
  std::cout << "smoke passed\n";
}

void run_cleanup(ObjectOps& ops, const Config& config) {
  const std::vector<std::string> names = ops.list_prefix(config.prefix);
  for (const std::string& name : names) {
    ops.remove(name);
    std::cout << "removed " << name << "\n";
  }
  std::cout << "removed " << names.size() << " object(s) with prefix "
            << config.prefix << "\n";
}

}  // namespace analyzer

namespace analyzer {
namespace {

using Clock = std::chrono::steady_clock;

struct BenchControl {
  std::mutex error_mu;
  std::string error;
  std::atomic<bool> failed{false};

  std::mutex barrier_mu;
  std::condition_variable barrier_cv;
  std::uint64_t prefill_done{0};
  bool start_bench{false};
  bool abort_bench{false};
  Clock::time_point warmup_end{};
  Clock::time_point run_end{};

  void fail(const std::string& message) {
    std::lock_guard<std::mutex> lock(error_mu);
    if (failed.load(std::memory_order_relaxed)) {
      return;
    }
    error = message;
    failed.store(true, std::memory_order_release);
  }

  std::string error_message() {
    std::lock_guard<std::mutex> lock(error_mu);
    return error.empty() ? "benchmark failed" : error;
  }
};

std::string rados_message(const std::string& action, int rc) {
  return action + ": " + std::strerror(-rc) + " (" + std::to_string(rc) + ")";
}

struct Worker;

struct Slot {
  Worker* worker{nullptr};
  rados_completion_t completion{nullptr};
  std::string buffer;
  std::string oid;
  std::uint64_t offset{0};
  Clock::time_point start{};
  Clock::time_point end{};
  int rc{0};
  bool in_flight{false};
  std::atomic<bool> done{false};
};

void on_aio_complete(rados_completion_t completion, void* arg);

struct Worker {
  Worker(int id, rados_ioctx_t io, const Config& config, BenchControl& control)
      : id_(id), io_(io), config_(config), control_(control) {}

  std::mutex& mutex() { return mutex_; }
  std::condition_variable& cv() { return cv_; }

  void run() {
    try {
      prefill();
    } catch (const std::exception& ex) {
      control_.fail(ex.what());
    }
    if (!wait_for_start()) {
      return;
    }
    try {
      issue_loop();
    } catch (const std::exception& ex) {
      control_.fail(ex.what());
    }
    drain();
  }

  const LatencyHistogram& histogram() const { return histogram_; }
  bool counted() const { return counted_; }
  Clock::time_point last_complete() const { return last_complete_; }

 private:
  bool wait_for_start() {
    std::unique_lock<std::mutex> lock(control_.barrier_mu);
    ++control_.prefill_done;
    control_.barrier_cv.notify_all();
    control_.barrier_cv.wait(lock, [&] {
      return control_.start_bench || control_.abort_bench;
    });
    if (control_.abort_bench) {
      return false;
    }
    warmup_end_ = control_.warmup_end;
    run_end_ = control_.run_end;
    return true;
  }

  void prefill() {
    if (config_.op != "read") {
      return;
    }
    const std::string payload = make_pattern(static_cast<std::size_t>(config_.object_size), 0xA5);
    for (std::uint64_t index = static_cast<std::uint64_t>(id_);
         index < config_.objects && !control_.failed.load(std::memory_order_acquire);
         index += config_.threads) {
      const std::string oid = bench_object_name(config_.prefix, index);
      check_ok(rados_write_full(io_, oid.c_str(), payload.data(), payload.size()),
               "prefill " + oid);
    }
  }

  void issue_loop() {
    slots_.reserve(static_cast<std::size_t>(config_.iodepth));
    for (std::uint64_t i = 0; i < config_.iodepth; ++i) {
      auto slot = std::make_unique<Slot>();
      slot->worker = this;
      if (config_.op == "write") {
        slot->buffer = make_pattern(static_cast<std::size_t>(config_.io_size), 0xA5);
      } else {
        slot->buffer.assign(static_cast<std::size_t>(config_.io_size), '\0');
      }
      slots_.push_back(std::move(slot));
    }

    while (!control_.failed.load(std::memory_order_acquire)) {
      harvest();
      if (control_.failed.load(std::memory_order_acquire)) {
        break;
      }
      const bool open = Clock::now() < run_end_;
      if (open) {
        for (const auto& slot : slots_) {
          if (!slot->in_flight && !submit(*slot)) {
            break;
          }
        }
      }
      if (!any_in_flight()) {
        if (!open || Clock::now() >= run_end_) {
          break;
        }
        continue;
      }
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait_for(lock, std::chrono::milliseconds(200), [&] {
        return any_done() || control_.failed.load(std::memory_order_acquire);
      });
    }
  }

  bool submit(Slot& slot) {
    if (control_.failed.load(std::memory_order_acquire) || Clock::now() >= run_end_) {
      return false;
    }
    const IoLocation location =
        sequential_location(static_cast<std::uint64_t>(id_), step_, config_.threads,
                            config_.objects, config_.object_size, config_.io_size);
    ++step_;
    slot.oid = bench_object_name(config_.prefix, location.object_index);
    slot.offset = location.offset;
    slot.done.store(false, std::memory_order_relaxed);
    slot.start = Clock::now();
    slot.in_flight = true;

    const int created = rados_aio_create_completion(&slot, on_aio_complete, nullptr,
                                                    &slot.completion);
    if (created < 0) {
      slot.in_flight = false;
      control_.fail(rados_message("create completion", created));
      return false;
    }

    int rc = 0;
    if (config_.op == "write") {
      rc = rados_aio_write(io_, slot.oid.c_str(), slot.completion, slot.buffer.data(),
                           slot.buffer.size(), slot.offset);
    } else {
      rc = rados_aio_read(io_, slot.oid.c_str(), slot.completion, slot.buffer.data(),
                          slot.buffer.size(), slot.offset);
    }
    if (rc < 0) {
      rados_aio_release(slot.completion);
      slot.completion = nullptr;
      slot.in_flight = false;
      control_.fail(rados_message(config_.op + " " + slot.oid, rc));
      return false;
    }
    return true;
  }

  void harvest() {
    for (const auto& slot_ptr : slots_) {
      Slot& slot = *slot_ptr;
      if (!slot.in_flight || !slot.done.load(std::memory_order_acquire)) {
        continue;
      }
      rados_aio_wait_for_complete_and_cb(slot.completion);
      const int rc = slot.rc;
      const Clock::time_point start = slot.start;
      const Clock::time_point end = slot.end;
      const std::string oid = slot.oid;
      rados_aio_release(slot.completion);
      slot.completion = nullptr;
      slot.in_flight = false;

      if (rc < 0) {
        control_.fail(rados_message(config_.op + " " + oid, rc));
        continue;
      }
      if (config_.op == "read" &&
          static_cast<std::uint64_t>(rc) != config_.io_size) {
        control_.fail("read " + oid + ": short read " + std::to_string(rc) + " of " +
                      std::to_string(config_.io_size));
        continue;
      }
      if (config_.op == "write" && rc != 0) {
        control_.fail("write " + oid + ": unexpected result " + std::to_string(rc));
        continue;
      }
      if (start >= warmup_end_) {
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start)
                            .count();
        histogram_.add(ns < 0 ? 0 : static_cast<std::uint64_t>(ns));
        last_complete_ = end;
        counted_ = true;
      }
    }
  }

  void drain() {
    while (any_in_flight()) {
      harvest();
      if (!any_in_flight()) {
        break;
      }
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait_for(lock, std::chrono::milliseconds(200), [&] { return any_done(); });
    }
  }

  bool any_in_flight() const {
    for (const auto& slot : slots_) {
      if (slot->in_flight) {
        return true;
      }
    }
    return false;
  }

  bool any_done() const {
    for (const auto& slot : slots_) {
      if (slot->in_flight && slot->done.load(std::memory_order_acquire)) {
        return true;
      }
    }
    return false;
  }

  int id_;
  rados_ioctx_t io_;
  const Config& config_;
  BenchControl& control_;
  std::mutex mutex_;
  std::condition_variable cv_;
  std::vector<std::unique_ptr<Slot>> slots_;
  std::uint64_t step_{0};
  Clock::time_point warmup_end_{};
  Clock::time_point run_end_{};
  LatencyHistogram histogram_;
  Clock::time_point last_complete_{};
  bool counted_{false};
};

void on_aio_complete(rados_completion_t completion, void* arg) {
  auto* slot = static_cast<Slot*>(arg);
  slot->end = Clock::now();
  slot->rc = rados_aio_get_return_value(completion);
  slot->done.store(true, std::memory_order_release);
  std::lock_guard<std::mutex> lock(slot->worker->mutex());
  slot->worker->cv().notify_one();
}

struct JoinThreads {
  BenchControl& control;
  std::vector<std::thread>& threads;
  ~JoinThreads() {
    {
      std::lock_guard<std::mutex> lock(control.barrier_mu);
      control.abort_bench = true;
      control.barrier_cv.notify_all();
    }
    for (std::thread& thread : threads) {
      if (thread.joinable()) {
        thread.join();
      }
    }
  }
};

double seconds_between(Clock::time_point begin, Clock::time_point end) {
  return std::chrono::duration<double>(end - begin).count();
}

}  // namespace

void run_bench(rados_ioctx_t io, const Config& config) {
  BenchControl control;
  std::vector<std::unique_ptr<Worker>> workers;
  workers.reserve(static_cast<std::size_t>(config.threads));
  for (std::uint64_t id = 0; id < config.threads; ++id) {
    workers.push_back(std::make_unique<Worker>(static_cast<int>(id), io, config, control));
  }

  if (config.op == "read") {
    std::cout << "prefilling " << config.objects << " object(s)\n";
  }

  std::vector<std::thread> threads;
  threads.reserve(workers.size());
  JoinThreads join{control, threads};
  for (const auto& worker : workers) {
    Worker* raw = worker.get();
    threads.emplace_back([raw] { raw->run(); });
  }

  {
    std::unique_lock<std::mutex> lock(control.barrier_mu);
    control.barrier_cv.wait(lock, [&] {
      return control.prefill_done == config.threads;
    });
    if (control.failed.load(std::memory_order_acquire)) {
      control.abort_bench = true;
    } else {
      const Clock::time_point start = Clock::now();
      control.warmup_end = start + std::chrono::seconds(config.warmup_sec);
      control.run_end = control.warmup_end + std::chrono::seconds(config.runtime_sec);
      control.start_bench = true;
    }
    control.barrier_cv.notify_all();
  }

  for (std::thread& thread : threads) {
    thread.join();
  }

  if (control.failed.load(std::memory_order_acquire)) {
    throw std::runtime_error(control.error_message());
  }

  rados_aio_flush(io);

  LatencyHistogram total;
  Clock::time_point last_complete{};
  bool any_counted = false;
  for (const auto& worker : workers) {
    total.merge(worker->histogram());
    if (!worker->counted()) {
      continue;
    }
    if (!any_counted || worker->last_complete() > last_complete) {
      last_complete = worker->last_complete();
    }
    any_counted = true;
  }

  double elapsed_s = static_cast<double>(config.runtime_sec);
  if (any_counted && last_complete > control.warmup_end) {
    elapsed_s = seconds_between(control.warmup_end, last_complete);
  }
  const BenchReport report =
      make_bench_report(total.samples(), config.io_size, elapsed_s);
  write_bench_report(std::cout, config, total, report);
}

}  // namespace analyzer

#endif
