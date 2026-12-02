#pragma once

#include "config.hpp"

#include <rados/librados.h>

#include <cstdint>
#include <string>

namespace analyzer {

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

}  // namespace analyzer
