# Design

## Commands

`smoke` is a single-threaded correctness check. It writes a full object, checks the size and bytes, overwrites the tail with `rados_write`, checks the whole object again, and deletes it. A failure after the object exists removes that object.

`cleanup` lists the pool and deletes names that start with the prefix. It walks the whole pool, so it belongs on a bench pool.

`bench` is the measurement command. The access pattern is sequential. Random I/O is a later change.

## Address space

Objects are named `<prefix>.00000000` upward. Each object is `object_size` bytes. Transfers are `io_size` bytes at aligned offsets.

Worker `w` at step `n` uses block `(w + n * threads) mod total_blocks`. The block selects the object index and the offset inside that object. Workers therefore stride through the same address space instead of sharing one cursor.

## Concurrency

The model is closed-loop. A worker submits until it has `iodepth` operations outstanding, then waits for one to finish and submits another. The pipeline stays full through warmup so the scored window does not include connection setup.

Completion time is taken in the librados completion callback. That is the ack: the write is in memory on the replicas, not necessarily on stable storage.

## Payload

Writes use a deterministic byte pattern so the objects are not all zeros. Reads check that librados returned `io_size` bytes. The hot path does not compare payload bytes.

Read runs call `rados_write_full` for every object before the timed window. Workers split that prefill by object index.

## Measurement

Each worker has its own histogram. Samples are nanoseconds. Percentiles use the inclusive upper edge of a log2 bucket, so p50 and p99 are bucket bounds rather than exact samples. Min, max, and mean use the raw samples.

Throughput is counted operations and bytes divided by the measured elapsed time. The elapsed time includes completion of operations that were submitted before the runtime deadline and finished just after it.

## Configuration

`config/benchmark.yaml` holds the default bench settings. `scripts/run_benchmark.sh` maps that file onto the CLI. The binary itself reads only command-line flags.
