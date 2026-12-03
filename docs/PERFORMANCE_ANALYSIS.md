# Performance analysis

No cluster measurements are recorded yet. This note is how to read a run once one exists.

## What a summary means

A bench line such as `op=write pattern=seq threads=4 iodepth=16` is one closed-loop test. Total depth is threads times iodepth. IOPS and MiB/s use the same counted operations. Latency is the ack time, from submit until the completion callback. It is not the time until the write is on stable storage.

p50, p95, and p99 are upper edges of log2 histogram buckets. Compare those percentiles across runs. Do not treat a 1-microsecond difference inside one bucket as a real change.

`elapsed_s` can be a little longer than `--runtime` because the last submitted operations are allowed to finish and are included.

## How to compare

Keep the pool, object size, I/O size, thread count, and depth fixed when comparing client builds. Change one of those when the question is about the workload.

Read runs pay for a prefill. Do not compare a read summary with a write summary from a different object size.

Replicated pools and erasure-coded pools are different tests. Record which one you used next to the output in `results/`.

A useful check is `rados bench` on the same pool with a similar block size and duration. Use it to see whether the tool is in the same range, not as a pass/fail threshold.

## What will dominate

For small I/O, latency and in-flight depth dominate IOPS. For large I/O, bytes moved per operation dominate MiB/s. Raising threads without raising depth mostly adds clients that share the same I/O context. Raising depth keeps more operations outstanding per client.

Warmup exists so the scored window does not include monitor connection and the first object creations. A warmup of zero is valid and usually noisier.
