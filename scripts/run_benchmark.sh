#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
config="${1:-$root/config/benchmark.yaml}"
binary="${RADOS_IO_ANALYZER:-$root/build/rados-io-analyzer}"

if [[ ! -x "$binary" ]]; then
  echo "binary not found: $binary" >&2
  echo "build it with: cmake -S \"$root\" -B \"$root/build\" && cmake --build \"$root/build\"" >&2
  exit 1
fi

value() {
  local key="$1"
  awk -v key="$key" '$1 == key":" { print $2; exit }' "$config"
}

exec "$binary" bench \
  --pool "$(value pool)" \
  --conf "$(value conf)" \
  --cluster "$(value cluster)" \
  --name "$(value name)" \
  --op "$(value op)" \
  --threads "$(value threads)" \
  --iodepth "$(value iodepth)" \
  --objects "$(value objects)" \
  --object-size "$(value object_size)" \
  --io-size "$(value io_size)" \
  --warmup "$(value warmup)" \
  --runtime "$(value runtime)" \
  --prefix "$(value prefix)"
