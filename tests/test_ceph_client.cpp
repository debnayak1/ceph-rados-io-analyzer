#include "workload.h"

#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void expect(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL " << message << "\n";
    ++g_failures;
  }
}

}  // namespace

int main() {
  expect(analyzer::full_client_name("") == "", "empty client");
  expect(analyzer::full_client_name("admin") == "client.admin", "short id");
  expect(analyzer::full_client_name("client.admin") == "client.admin", "full name");
  expect(analyzer::full_client_name("osd.0") == "osd.0", "dotted name stays");

  if (g_failures != 0) {
    std::cerr << g_failures << " failure(s)\n";
    return 1;
  }
  std::cout << "test_ceph_client passed\n";
  return 0;
}
