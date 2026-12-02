cmake_minimum_required(VERSION 3.16)
project(ceph-rados-io-analyzer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

function(analyzer_warnings target)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
endfunction()

add_executable(config_test
  tests/config_test.cpp
  src/config.cpp
  src/metrics.cpp
)
target_include_directories(config_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
analyzer_warnings(config_test)

enable_testing()
add_test(NAME config_test COMMAND config_test)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBRADOS IMPORTED_TARGET librados)

if(LIBRADOS_FOUND)
  add_executable(rados-io-analyzer
    src/main.cpp
    src/config.cpp
    src/cluster.cpp
    src/objects.cpp
    src/commands.cpp
    src/metrics.cpp
    src/bench.cpp
  )
  target_include_directories(rados-io-analyzer PRIVATE ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(rados-io-analyzer PRIVATE PkgConfig::LIBRADOS Threads::Threads)
  analyzer_warnings(rados-io-analyzer)
else()
  message(WARNING
    "librados was not found. config_test will build, but rados-io-analyzer "
    "needs librados (pkg-config name: librados).")
endif()
