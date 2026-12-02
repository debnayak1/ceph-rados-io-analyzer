#pragma once

#include <cstdint>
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

std::string usage();
std::uint64_t parse_size(std::string_view text);
std::uint64_t parse_u64(std::string_view text);
std::string full_client_name(std::string_view name);
std::string smoke_object_name(const Config& config);
ParseResult parse_args(int argc, char** argv);

}  // namespace analyzer
