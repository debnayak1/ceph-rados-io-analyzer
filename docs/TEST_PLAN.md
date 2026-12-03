# Test plan

## Unit tests

These run without a Ceph cluster.

| Test | Covers |
| --- | --- |
| `test_workload` | Size suffixes, smoke and bench parsing, rejected sizes and prefixes, sequential block mapping, object names, payload pattern |
| `test_metrics` | Histogram min, mean, max, p50, p99, merge, and the bench report math and text |
| `test_ceph_client` | Empty client name, short id `admin` becoming `client.admin`, and names that already contain a dot |

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Cluster tests

Run these on a host with librados and a disposable pool.

1. `smoke` with the default 4096-byte object. Expect `read ok`, `delete ok`, and `smoke passed`.
2. `smoke` with `--object-size 4K` and `--update-size 128`.
3. `bench` write for a short runtime, then `cleanup`, and confirm the prefixed objects are gone.
4. `bench` read with `--object-size` larger than `--io-size`. Confirm a prefill line appears before the summary.
5. Repeat one write configuration and compare IOPS with `rados bench` on the same pool. The numbers will not match exactly. A large gap means the tool's window or depth is not what you think.
6. Point `smoke` at a missing pool and confirm a non-zero exit and an error line.

## Edges

- `--warmup 0` still prints a summary
- `--threads` above 1024 is rejected before any connection
- An object size that is not a multiple of the I/O size is rejected
- A failed smoke does not leave the smoke object behind
