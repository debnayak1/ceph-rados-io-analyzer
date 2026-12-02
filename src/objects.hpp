#pragma once

#include <rados/librados.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace analyzer {

class ObjectOps {
 public:
  explicit ObjectOps(rados_ioctx_t io) : io_(io) {}

  void write_full(const std::string& oid, std::string_view data);
  void write_at(const std::string& oid, std::string_view data, std::uint64_t offset);
  std::string read(const std::string& oid, std::size_t length, std::uint64_t offset);
  void remove(const std::string& oid);
  std::optional<std::uint64_t> stat_size(const std::string& oid);
  std::vector<std::string> list_prefix(const std::string& prefix);

 private:
  rados_ioctx_t io_;
};

}  // namespace analyzer
