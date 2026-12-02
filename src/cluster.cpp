#include "cluster.hpp"

#include "error.hpp"

#include <array>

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
