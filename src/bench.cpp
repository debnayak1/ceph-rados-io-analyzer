#include "bench.hpp"

#include "error.hpp"
#include "metrics.hpp"
#include "pattern.hpp"
#include "workload.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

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

double ns_to_us(double nanoseconds) { return nanoseconds / 1000.0; }

void print_summary(const Config& config, const LatencyHistogram& histogram,
                   double elapsed_s) {
  const std::uint64_t ops = histogram.samples();
  const std::uint64_t bytes =
      ops == 0 || config.io_size > std::numeric_limits<std::uint64_t>::max() / ops
          ? 0
          : ops * config.io_size;
  const double iops = elapsed_s > 0 ? static_cast<double>(ops) / elapsed_s : 0;
  const double mib_s = elapsed_s > 0
                           ? static_cast<double>(bytes) / (1024.0 * 1024.0) / elapsed_s
                           : 0;

  std::cout << "bench op=" << config.op << " pattern=seq"
            << " threads=" << config.threads << " iodepth=" << config.iodepth
            << " objects=" << config.objects
            << " object_size=" << config.object_size
            << " io_size=" << config.io_size << "\n";
  std::cout << "warmup_s=" << config.warmup_sec
            << " runtime_s=" << config.runtime_sec << "\n";

  std::ostringstream rates;
  rates << std::fixed << "ops=" << histogram.samples()
        << " bytes=" << bytes << " elapsed_s="
        << std::setprecision(3) << elapsed_s << " iops=" << std::setprecision(1)
        << iops << " mib_s=" << std::setprecision(3) << mib_s;
  std::cout << rates.str() << "\n";

  std::ostringstream latency;
  latency << std::fixed << std::setprecision(1)
          << "latency_us min=" << ns_to_us(static_cast<double>(histogram.min_ns()))
          << " mean=" << ns_to_us(histogram.mean_ns())
          << " p50=" << ns_to_us(static_cast<double>(histogram.percentile_ns(0.50)))
          << " p95=" << ns_to_us(static_cast<double>(histogram.percentile_ns(0.95)))
          << " p99=" << ns_to_us(static_cast<double>(histogram.percentile_ns(0.99)))
          << " max=" << ns_to_us(static_cast<double>(histogram.max_ns()));
  std::cout << latency.str() << "\n";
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
  print_summary(config, total, elapsed_s);
}

}  // namespace analyzer
