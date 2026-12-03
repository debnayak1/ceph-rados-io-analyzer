#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace analyzer {

struct Config {
  std::string cluster{"ceph"};
  std::string client;
  std::string conf;
  std::string keyring;
  std::string mon_host;
  std::string pool;
  std::string command;
  std::string object;
  std::string prefix{"rados-io-analyzer"};
  std::string op{"write"};
  std::uint64_t object_size{4096};
  std::uint64_t io_size{0};
  std::uint64_t update_size{0};
  std::uint64_t threads{4};
  std::uint64_t iodepth{16};
  std::uint64_t objects{16};
  std::uint64_t runtime_sec{10};
  std::uint64_t warmup_sec{2};
};

struct ParseResult {
  enum class Kind { Ok, Help, Error };

  Kind kind{Kind::Ok};
  Config config;
  std::string message;

  static ParseResult ok(Config config) {
    ParseResult result;
    result.kind = Kind::Ok;
    result.config = std::move(config);
    return result;
  }

  static ParseResult help(std::string message) {
    ParseResult result;
    result.kind = Kind::Help;
    result.message = std::move(message);
    return result;
  }

  static ParseResult error(std::string message) {
    ParseResult result;
    result.kind = Kind::Error;
    result.message = std::move(message);
    return result;
  }
};

struct IoLocation {
  std::uint64_t object_index{0};
  std::uint64_t offset{0};
};

std::string usage();
std::uint64_t parse_size(std::string_view text);
std::uint64_t parse_u64(std::string_view text);
std::string full_client_name(std::string_view name);
std::string smoke_object_name(const Config& config);
ParseResult parse_args(int argc, char** argv);

inline char pattern_byte(std::size_t index, std::uint8_t tag) {
  return static_cast<char>(
      static_cast<std::uint8_t>(tag + static_cast<std::uint8_t>(index * 131u)));
}

inline std::string make_pattern(std::size_t size, std::uint8_t tag) {
  std::string out(size, '\0');
  for (std::size_t i = 0; i < size; ++i) {
    out[i] = pattern_byte(i, tag);
  }
  return out;
}

inline std::string bench_object_name(std::string_view prefix, std::uint64_t index) {
  char suffix[32];
  std::snprintf(suffix, sizeof(suffix), ".%08llu",
                static_cast<unsigned long long>(index));
  std::string name;
  name.reserve(prefix.size() + sizeof(suffix));
  name.append(prefix);
  name.append(suffix);
  return name;
}

inline IoLocation sequential_location(std::uint64_t worker, std::uint64_t step,
                                      std::uint64_t threads, std::uint64_t objects,
                                      std::uint64_t object_size,
                                      std::uint64_t io_size) {
  const std::uint64_t blocks_per_object = object_size / io_size;
  const std::uint64_t total_blocks = objects * blocks_per_object;
  const std::uint64_t step_mod = step % total_blocks;
  const std::uint64_t block = (worker + step_mod * threads) % total_blocks;
  return IoLocation{block / blocks_per_object,
                    (block % blocks_per_object) * io_size};
}

}  // namespace analyzer
