#include "config.hpp"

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
