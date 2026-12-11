#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Neko AI
#
# Reproducible CPU benchmark harness for AvanT. It records the host and build
# identity, executes deterministic AHNR machines, and writes raw reports plus a
# median summary. It is intentionally not part of the unit-test suite.

set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
BENCH="${AVANT_BENCH_BIN:-$ROOT/build/release/avant_bench}"
SAMPLES="${AVANT_BENCH_SAMPLES:-5}"
WARMUP="${AVANT_BENCH_WARMUP:-0}"
THREADS="${AVANT_BENCH_THREADS:-1}"
SIZES="${AVANT_BENCH_SIZES:-64 128 256}"
OUT="${1:-$ROOT/benchmarks/results/$(date -u +%Y%m%dT%H%M%SZ)}"

fail() {
  printf '%s\n' "benchmark: $*" >&2
  exit 1
}

[ -x "$BENCH" ] || fail "benchmark binary not found at $BENCH
Build it with:
  cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -DAVANT_BUILD_BENCHMARKS=ON
  cmake --build build/release --target avant_bench"
command -v python3 >/dev/null 2>&1 || fail "python3 is required"
mkdir -p "$OUT/raw"

"$BENCH" --capabilities > "$OUT/capabilities.json"
{
  printf 'timestamp=%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  printf 'git_commit=%s\n' "$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || printf unknown)"
  printf 'git_dirty=%s\n' "$(git -C "$ROOT" status --porcelain 2>/dev/null | wc -l | tr -d ' ')"
  printf 'uname=%s\n' "$(uname -a 2>/dev/null || printf unknown)"
  printf 'os_release=%s\n' "$(tr '\n' ' ' < /etc/os-release 2>/dev/null || printf unknown)"
  printf 'cpu_model=%s\n' "$(awk -F: '/^model name/{gsub(/^[ \t]+/, "", $2); print $2; exit}' /proc/cpuinfo 2>/dev/null || printf unknown)"
  printf 'compiler=%s\n' "$(c++ --version 2>/dev/null | head -n 1 || printf unknown)"
  printf 'build=%s\n' "$BENCH"
  printf 'samples=%s\n' "$SAMPLES"
  printf 'warmup=%s\n' "$WARMUP"
  printf 'requested_threads=%s\n' "$THREADS"
  printf 'sizes=%s\n' "$SIZES"
} > "$OUT/environment.txt"

printf 'label,operation,dtype,matrix_size,threads,sample,wall_time_us,cpu_time_us,checksum,node_count,memory_peak_bytes,succeeded\n' > "$OUT/samples.csv"

run_case() {
  operation="$1"
  dtype="$2"
  size="$3"
  label="${operation}-${dtype}-${size}"
  raw="$OUT/raw/${label}.json"

  "$BENCH" --operation "$operation" --dtype "$dtype" \
    --matrix-size "$size" --threads "$THREADS" --warmup "$WARMUP" \
    --samples "$SAMPLES" > "$raw" || fail "case $label failed"

  python3 - "$raw" "$OUT/samples.csv" <<'PY'
import csv
import json
import sys

raw_path, csv_path = sys.argv[1], sys.argv[2]
with open(raw_path, encoding="utf-8") as handle:
    report = json.load(handle)
with open(csv_path, "a", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle)
    for index, sample in enumerate(report["samples"]):
        writer.writerow([
            f'{report["operation"]}-{report["dtype"]}-{report["matrix_size"]}',
            report["operation"],
            report["dtype"],
            report["matrix_size"],
            report["threads"],
            index,
            sample["wall_time_us"],
            sample["cpu_time_us"],
            sample["checksum"],
            sample["node_count"],
            sample["memory"]["peak_bytes"],
            sample["succeeded"],
        ])
PY
}

for size in $SIZES; do
  run_case matmul uint64 "$size"
  run_case matmul f64 "$size"
  run_case attention f64 "$size"
  run_case layer_norm f64 "$size"
  run_case reduce_sum f64 "$size"
  run_case transpose f64 "$size"
done

python3 - "$OUT/samples.csv" "$OUT/summary.csv" <<'PY'
import csv
import statistics
import sys
from collections import defaultdict

rows = defaultdict(list)
with open(sys.argv[1], encoding="utf-8") as handle:
    for row in csv.DictReader(handle):
        if row["succeeded"] == "True":
            rows[(row["label"], row["operation"], row["dtype"],
                  row["matrix_size"], row["threads"])].append(
                int(row["wall_time_us"]))

with open(sys.argv[2], "w", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle)
    writer.writerow(["label", "operation", "dtype", "matrix_size", "threads",
                     "samples", "min_us", "median_us", "max_us"])
    for key, values in sorted(rows.items()):
        writer.writerow([*key, len(values), min(values),
                         int(statistics.median(values)), max(values)])
PY

printf 'results: %s\n' "$OUT"
printf 'raw:     %s/raw\n' "$OUT"
printf 'summary: %s/summary.csv\n' "$OUT"
