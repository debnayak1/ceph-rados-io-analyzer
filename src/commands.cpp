#include "commands.hpp"

#include "pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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
