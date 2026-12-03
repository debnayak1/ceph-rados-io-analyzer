#pragma once

#include <rados/librados.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace analyzer {

struct Config;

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

class Cluster {
 public:
  class IoContext {
   public:
    IoContext() = default;
    ~IoContext();

    IoContext(const IoContext&) = delete;
    IoContext& operator=(const IoContext&) = delete;
    IoContext(IoContext&& other) noexcept;
    IoContext& operator=(IoContext&& other) noexcept;

    rados_ioctx_t get() const { return io_; }
    std::int64_t id() const;

   private:
    friend class Cluster;
    explicit IoContext(rados_ioctx_t io) : io_(io) {}
    void reset();

    rados_ioctx_t io_{nullptr};
  };

  explicit Cluster(const Config& config);
  ~Cluster();

  Cluster(const Cluster&) = delete;
  Cluster& operator=(const Cluster&) = delete;

  std::string fsid() const;
  IoContext open_pool(const std::string& pool) const;

 private:
  rados_t cluster_{nullptr};
};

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

void run_smoke(ObjectOps& ops, const Config& config);
void run_cleanup(ObjectOps& ops, const Config& config);
void run_bench(rados_ioctx_t io, const Config& config);

}  // namespace analyzer
