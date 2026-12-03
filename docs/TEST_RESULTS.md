# Test results

## Unit tests

Date: 2026-12-02.

Host: macOS, Apple Clang, no librados package installed.

`ctest` ran `test_workload`, `test_metrics`, and `test_ceph_client` after the source was moved into `include/` and `src/`. All three passed.

The analyzer binary was not linked on this host because `pkg-config` cannot find `librados`.

## Cluster tests

Not run. There is no Ceph cluster available in the current setup, so smoke, bench, cleanup, and any comparison with `rados bench` have no results yet.

Save a later run with:

```bash
./scripts/run_benchmark.sh config/benchmark.yaml | tee results/bench.txt
```
