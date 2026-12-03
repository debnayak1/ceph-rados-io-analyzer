# Architecture

`main` parses arguments, connects, opens one pool I/O context, and dispatches `smoke`, `cleanup`, or `bench`.

```text
main
  workload.h        Config and CLI parsing
  ceph_client.h     Cluster, IoContext, ObjectOps
  workload engine   smoke, cleanup, and the AIO workers
  metrics.h         per-worker latency histogram
  reporter.h        throughput and latency text
```

## Modules

| Module | Role |
| --- | --- |
| `ceph_client` | RAII around `rados_t` and `rados_ioctx_t`. Synchronous create, read, overwrite, stat, list, and delete. |
| `workload` | CLI, object naming, sequential offsets, smoke, cleanup, and the benchmark workers. |
| `metrics` | Log-scale latency histogram. Workers merge their histograms after they join. |
| `reporter` | Turns a histogram and an elapsed time into the stdout summary. |

One cluster handle and one I/O context are shared by the workers. librados allows concurrent reads and writes on one context. The context's namespace, snapshot, and locator stay unchanged.

## Lifetime

`IoContext` is destroyed before `Cluster`. Each in-flight slot owns its buffer and completion until the worker sees the completion callback finish, then releases the completion. If thread startup fails, workers waiting on the start barrier are aborted and joined.

## What is scored

Prefill and warmup run the same I/O path and are omitted from the histogram. An operation counts when it was submitted at or after the warmup deadline and completed successfully. Elapsed time runs from that deadline to the latest counted completion.
