#pragma once

#include <cstring>
#include <stdexcept>
#include <string>

namespace analyzer {

class RadosError : public std::runtime_error {
 public:
  RadosError(const std::string& action, int rc)
      : std::runtime_error(action + ": " + std::strerror(-rc) + " (" +
                           std::to_string(rc) + ")"),
        rc_(rc) {}

  int code() const noexcept { return rc_; }

 private:
  int rc_;
};

inline void check_ok(int rc, const std::string& action) {
  if (rc < 0) {
    throw RadosError(action, rc);
  }
}

}  // namespace analyzer
