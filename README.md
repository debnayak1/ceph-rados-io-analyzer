# Ceph RADOS I/O Analyzer

A C++17 client that connects to a Ceph cluster with librados, checks object create/read/update/delete, and runs a multithreaded sequential benchmark.

The benchmark keeps a fixed number of asynchronous reads or writes in flight, then reports throughput and latency. Object size and I/O size are separate settings.

## Build

The analyzer binary needs `librados` (`pkg-config` name `librados`). The unit tests build without it.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run

```bash
./build/rados-io-analyzer smoke --pool bench --conf /etc/ceph/ceph.conf
./build/rados-io-analyzer bench --pool bench --conf /etc/ceph/ceph.conf --object-size 1M --io-size 64K
./scripts/run_benchmark.sh config/benchmark.yaml
./build/rados-io-analyzer cleanup --pool bench --conf /etc/ceph/ceph.conf
```

`cleanup` deletes objects whose names start with `--prefix`. Use a bench pool.

## Layout

```text
include/     ceph_client, workload, metrics, reporter
src/         implementations and main
tests/       unit tests that do not need a live cluster
config/      default benchmark settings
scripts/     launch the benchmark from the yaml file
docs/        requirements, design, tests, and troubleshooting
results/     saved benchmark output
screenshots/ captured report output
```

More detail is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/DESIGN.md](docs/DESIGN.md).
