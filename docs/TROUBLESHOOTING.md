# Troubleshooting

## The binary did not build

`pkg-config --exists librados` must succeed. Install the librados development package for the Ceph release you use, then reconfigure the build directory.

Unit tests still build when that package is absent.

## `read ceph config`

The default search did not find a conf file and `--mon-host` was not set. Pass `--conf /etc/ceph/ceph.conf`, or pass `--mon-host` and `--keyring`.

## `open pool`

The pool name is wrong, the user cannot access it, or the pool does not exist. This tool does not create pools.

## Authentication failures

`--name admin` is sent as `client.admin`. If the keyring is for another id, pass that full name and `--keyring`.

## Smoke data mismatch

The object changed during the check, or a short read was reported as a mismatch. Run smoke against an idle pool and a unique `--object` name.

## Read bench stops with a short read

The prefill did not cover that offset. Object size must be a multiple of I/O size. Objects created by an earlier write bench are only as long as the offsets that were written. Run `cleanup` before a read bench, or let the read command prefill.

## Benchmark fails immediately

Look at the first error line. A negative librados code is printed with `strerror`. Common causes are a full cluster, a missing object on read, or a client that cannot write.

## The tool is slow to exit

Workers drain in-flight operations before the process destroys the I/O context. A stuck OSD keeps that drain waiting.

## Cleanup deleted more than the bench objects

Cleanup deletes every default-namespace name that starts with `--prefix`. The default prefix is `rados-io-analyzer`. Do not point it at a pool that stores other objects under that prefix.

## Rejected settings

Threads, depth, object count, runtime, and buffer sizes have hard limits. The error string names the limit. Lower `--threads`, `--iodepth`, `--object-size`, or `--io-size` when the message is about the 1 GiB in-flight buffers or the 2 GiB read prefill.
