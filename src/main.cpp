#include "bench.hpp"
#include "cluster.hpp"
#include "commands.hpp"
#include "config.hpp"
#include "objects.hpp"

#include <iostream>
#include <rados/librados.h>

namespace {

void print_librados_version() {
  int major = 0;
  int minor = 0;
  int extra = 0;
  rados_version(&major, &minor, &extra);
  std::cout << "librados " << major << "." << minor << "." << extra << "\n";
}

}  // namespace

int main(int argc, char** argv) {
  const analyzer::ParseResult parsed = analyzer::parse_args(argc, argv);
  if (parsed.kind == analyzer::ParseResult::Kind::Help) {
    std::cout << parsed.message;
    return 0;
  }
  if (parsed.kind == analyzer::ParseResult::Kind::Error) {
    std::cerr << parsed.message << "\n";
    return 2;
  }

  try {
    print_librados_version();
    analyzer::Cluster cluster(parsed.config);
    std::cout << "connected cluster=" << parsed.config.cluster
              << " fsid=" << cluster.fsid() << "\n";

    analyzer::Cluster::IoContext io = cluster.open_pool(parsed.config.pool);
    std::cout << "opened pool " << parsed.config.pool << " id=" << io.id()
              << "\n";

    if (parsed.config.command == "bench") {
      analyzer::run_bench(io.get(), parsed.config);
    } else {
      analyzer::ObjectOps ops(io.get());
      if (parsed.config.command == "smoke") {
        analyzer::run_smoke(ops, parsed.config);
      } else {
        analyzer::run_cleanup(ops, parsed.config);
      }
    }
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "error: " << ex.what() << "\n";
    return 1;
  }
}
