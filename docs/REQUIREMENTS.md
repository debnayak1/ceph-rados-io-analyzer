# Requirements

## Build

- CMake 3.16 or newer
- A C++17 compiler
- pkg-config
- librados development files to link `rados-io-analyzer`
- pthreads

Unit tests for argument parsing, sequential layout, the latency histogram, and client-name normalization do not link librados.

## Cluster

- A reachable Ceph cluster and a pool that already exists
- A client identity with read and write permission on that pool
- Either a `ceph.conf` (and keyring), or `--mon-host` together with `--keyring`

`rados_create2` takes a full entity name. A short id such as `admin` is sent as `client.admin`.

## Tool behavior

- `smoke` creates one object, reads it back, overwrites a tail range, reads it again, and deletes it
- `bench` issues sequential reads or writes from several threads
- Each worker keeps `--iodepth` librados operations in flight
- `--object-size` is the object length and `--io-size` is the transfer size
- Object size must be a multiple of I/O size, and both must fit a single librados write
- Warmup seconds are not included in the scored window
- Read benchmarks fill every object before the timed window
- The report includes IOPS, MiB/s, and latency min, mean, p50, p95, p99, and max
- `cleanup` removes objects in the default namespace whose names start with the prefix

## Limits

- 1 to 1024 threads
- 1 to 256 in-flight operations per thread
- 1 to 1,000,000 objects
- Runtime from 1 to 86400 seconds
- In-flight buffers at most 1 GiB
- Read prefill buffers at most 2 GiB across workers

## Not in this version

- Random I/O
- CSV files and graphs
- Mixed read/write ratio in one run
