#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace analyzer {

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

}  // namespace analyzer
