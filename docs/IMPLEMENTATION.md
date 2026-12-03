# Implementation

## Files

| Path | Contents |
| --- | --- |
| `include/ceph_client.h`, `src/ceph_client.cpp` | `RadosError`, `Cluster`, `ObjectOps` |
| `include/workload.h`, `src/workload.cpp` | `Config`, parsing, naming, sequential layout, smoke, cleanup, AIO bench |
| `include/metrics.h`, `src/metrics.cpp` | `LatencyHistogram` |
| `include/reporter.h`, `src/reporter.cpp` | `BenchReport` and the text summary |
| `src/main.cpp` | process entry and command dispatch |

The benchmark portion of `src/workload.cpp` is compiled only for `rados-io-analyzer`, with `ANALYZER_WITH_RADOS`. Unit tests compile the same file without that definition, so they do not need librados headers.

## Connection

`Cluster` calls `rados_create2`, reads the conf file, applies `--keyring` and `--mon-host`, then `rados_connect`. The destructor calls `rados_shutdown`. If connect fails, shutdown still runs so the handle is released.

A missing default conf is ignored when `--mon-host` is set. An explicit `--conf` that cannot be read is an error.

## Smoke and cleanup

Smoke uses synchronous `rados_write_full`, `rados_stat`, `rados_read`, `rados_write`, and `rados_remove`. Cleanup uses `rados_nobjects_list_next` in the current namespace and copies each name before the next list call.

## Benchmark loop

Each worker owns `iodepth` slots. A slot holds the buffer, object name, offset, start time, and `rados_completion_t`. The completion callback stores the return code and end time, then wakes the worker. The worker harvests finished slots, records latency when the submit time is inside the scored window, and submits the next operation.

Buffers are filled once per slot. Object names are formatted per submit. librados copies the object name into the operation. The buffer must stay alive until the completion is released.

## Histogram

Bucket `i` covers latencies up to `(2^(i+1)) - 1` nanoseconds, except the last bucket. `percentile_ns` walks cumulative counts until it reaches `ceil(fraction * samples)`.

## Report

`make_bench_report` computes bytes, IOPS, and MiB/s. `write_bench_report` prints three lines: the workload, the rates, and the latency summary in microseconds.
