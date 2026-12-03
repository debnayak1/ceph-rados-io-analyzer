#include "ceph_client.h"

#include "workload.h"

#include <array>
#include <cerrno>
#include <ctime>
#include <optional>
#include <utility>

namespace analyzer {

Cluster::IoContext::~IoContext() { reset(); }

Cluster::IoContext::IoContext(IoContext&& other) noexcept : io_(other.io_) {
  other.io_ = nullptr;
}

Cluster::IoContext& Cluster::IoContext::operator=(IoContext&& other) noexcept {
  if (this != &other) {
    reset();
    io_ = other.io_;
    other.io_ = nullptr;
  }
  return *this;
}

void Cluster::IoContext::reset() {
  if (io_ != nullptr) {
    rados_ioctx_destroy(io_);
    io_ = nullptr;
  }
}

std::int64_t Cluster::IoContext::id() const { return rados_ioctx_get_id(io_); }

Cluster::Cluster(const Config& config) {
  const std::string client = full_client_name(config.client);
  const int created = rados_create2(
      &cluster_, config.cluster.c_str(),
      client.empty() ? nullptr : client.c_str(), 0);
  if (created < 0) {
    cluster_ = nullptr;
    throw RadosError("create cluster handle", created);
  }

  try {
    const char* conf_path = config.conf.empty() ? nullptr : config.conf.c_str();
    const int read_rc = rados_conf_read_file(cluster_, conf_path);
    if (read_rc < 0 && (!config.conf.empty() || config.mon_host.empty())) {
      throw RadosError(
          "read ceph config. Pass --conf, or --mon-host and --keyring",
          read_rc);
    }
    if (!config.keyring.empty()) {
      check_ok(rados_conf_set(cluster_, "keyring", config.keyring.c_str()),
               "set keyring");
    }
    if (!config.mon_host.empty()) {
      check_ok(rados_conf_set(cluster_, "mon_host", config.mon_host.c_str()),
               "set mon_host");
    }
    check_ok(rados_connect(cluster_), "connect to cluster");
  } catch (...) {
    rados_shutdown(cluster_);
    cluster_ = nullptr;
    throw;
  }
}

Cluster::~Cluster() {
  if (cluster_ != nullptr) {
    rados_shutdown(cluster_);
    cluster_ = nullptr;
  }
}

std::string Cluster::fsid() const {
  std::array<char, 37> buf{};
  check_ok(rados_cluster_fsid(cluster_, buf.data(), buf.size()),
           "read cluster fsid");
  return std::string(buf.data());
}

Cluster::IoContext Cluster::open_pool(const std::string& pool) const {
  rados_ioctx_t io = nullptr;
  check_ok(rados_ioctx_create(cluster_, pool.c_str(), &io),
           "open pool " + pool);
  return IoContext(io);
}

}  // namespace analyzer

namespace analyzer {
namespace {

class ObjectList {
 public:
  explicit ObjectList(rados_ioctx_t io) {
    check_ok(rados_nobjects_list_open(io, &ctx_), "open object list");
  }

  ~ObjectList() {
    if (ctx_ != nullptr) {
      rados_nobjects_list_close(ctx_);
    }
  }

  ObjectList(const ObjectList&) = delete;
  ObjectList& operator=(const ObjectList&) = delete;

  std::optional<std::string> next() {
    const char* entry = nullptr;
    const int rc = rados_nobjects_list_next(ctx_, &entry, nullptr, nullptr);
    if (rc == -ENOENT) {
      return std::nullopt;
    }
    if (rc < 0) {
      throw RadosError("list objects", rc);
    }
    return std::string(entry);
  }

 private:
  rados_list_ctx_t ctx_{nullptr};
};

bool starts_with(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() &&
         text.compare(0, prefix.size(), prefix) == 0;
}

}  // namespace

void ObjectOps::write_full(const std::string& oid, std::string_view data) {
  check_ok(rados_write_full(io_, oid.c_str(), data.data(), data.size()),
           "create " + oid);
}

void ObjectOps::write_at(const std::string& oid, std::string_view data,
                         std::uint64_t offset) {
  check_ok(rados_write(io_, oid.c_str(), data.data(), data.size(), offset),
           "update " + oid);
}

std::string ObjectOps::read(const std::string& oid, std::size_t length,
                            std::uint64_t offset) {
  std::string buffer(length, '\0');
  const int rc = rados_read(io_, oid.c_str(), buffer.data(), length, offset);
  if (rc < 0) {
    throw RadosError("read " + oid, rc);
  }
  if (static_cast<std::size_t>(rc) != length) {
    throw std::runtime_error("read " + oid + ": short read " +
                             std::to_string(rc) + " of " +
                             std::to_string(length));
  }
  return buffer;
}

void ObjectOps::remove(const std::string& oid) {
  check_ok(rados_remove(io_, oid.c_str()), "delete " + oid);
}

std::optional<std::uint64_t> ObjectOps::stat_size(const std::string& oid) {
  std::uint64_t size = 0;
  std::time_t mtime = 0;
  const int rc = rados_stat(io_, oid.c_str(), &size, &mtime);
  if (rc == -ENOENT) {
    return std::nullopt;
  }
  if (rc < 0) {
    throw RadosError("stat " + oid, rc);
  }
  return size;
}

std::vector<std::string> ObjectOps::list_prefix(const std::string& prefix) {
  ObjectList list(io_);
  std::vector<std::string> names;
  while (auto name = list.next()) {
    if (starts_with(*name, prefix)) {
      names.push_back(std::move(*name));
    }
  }
  return names;
}

}  // namespace analyzer
