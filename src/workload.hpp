#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace analyzer {

struct IoLocation {
  std::uint64_t object_index{0};
  std::uint64_t offset{0};
};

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
