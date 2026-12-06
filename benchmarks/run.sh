#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Neko AI
#
# Reproducible CPU benchmark harness for AvanT. It records the host and build
# identity, executes deterministic benchmark graphs, and writes raw reports plus
# a median summary. It is intentionally not part of the unit-test suite.

set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
AVANT_BIN="${AVANT_BIN:-$ROOT/build/release/avant}"
SAMPLES="${AVANT_BENCH_SAMPLES:-5}"
THREADS="${AVANT_BENCH_THREADS:-1}"
SIZES="${AVANT_BENCH_SIZES:-64 128 256}"
OUT="${1:-$ROOT/benchmarks/results/$(date -u +%Y%m%dT%H%M%SZ)}"

fail() {
  printf '%s\n' "benchmark: $*" >&2
  exit 1
}

[ -x "$AVANT_BIN" ] || fail "AvanT build not found at $AVANT_BIN"
command -v python3 >/dev/null 2>&1 || fail "python3 is required"
mkdir -p "$OUT/raw"

"$AVANT_BIN" version --json > "$OUT/version.json"
"$AVANT_BIN" doctor --json > "$OUT/doctor.json"
{
  printf 'timestamp=%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  printf 'git_commit=%s\n' "$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || printf unknown)"
  printf 'git_dirty=%s\n' "$(git -C "$ROOT" status --porcelain 2>/dev/null | wc -l | tr -d ' ')"
  printf 'uname=%s\n' "$(uname -a 2>/dev/null || printf unknown)"
  printf 'compiler=%s\n' "$(c++ --version 2>/dev/null | head -n 1 || printf unknown)"
  printf 'build=%s\n' "$AVANT_BIN"
  printf 'samples=%s\n' "$SAMPLES"
  printf 'requested_threads=%s\n' "$THREADS"
  printf 'sizes=%s\n' "$SIZES"
} > "$OUT/environment.txt"

THREADS="$(python3 - "$OUT/doctor.json" "$THREADS" <<'PY'
import json
import math
import sys

with open(sys.argv[1], encoding="utf-8") as handle:
    report = json.load(handle)
requested = int(sys.argv[2])
effective = float(report["cpu"]["effective_cpu_cores"])
limit = max(1, int(math.floor(effective)))
print(max(1, min(requested, limit)))
PY
)"
MEM_BYTES="$(python3 - "$OUT/doctor.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as handle:
    report = json.load(handle)
available = int(report["cpu"]["host_memory"]["effective_available_bytes"])
if available < 16 * 1024 * 1024:
    raise SystemExit("benchmark: effective host memory is below 16 MiB")
print(min(256 * 1024 * 1024, available // 2))
PY
)"
printf 'threads=%s\nmemory_bytes=%s\n' "$THREADS" "$MEM_BYTES" >> "$OUT/environment.txt"

printf 'label,operation,dtype,kind,backend,threads,matrix_size,sample,wall_time_us,cpu_time_us,checksum,node_count,memory_peak_bytes\n' > "$OUT/samples.csv"

run_case() {
  operation="$1"
  dtype="$2"
  kind="$3"
  backend="$4"
  size="$5"
  label="${operation}-${dtype}-${size}"
  spec="$OUT/raw/${label}.architecture.json"

  cat > "$spec" <<EOF
{
  "schema": "avant.architecture/v1",
  "id": "bench-${label}",
  "kind": "cpu",
  "provenance": "physical",
  "backend": "${backend}",
  "processing_units": [
    {
      "id": "unit:0",
      "kind": "${kind}",
      "count": 1,
      "threads": ${THREADS},
      "operations": ["${operation}"],
      "dtypes": ["${dtype}"]
    }
  ],
  "memory_spaces": [
    {
      "id": "host:0",
      "domain": "host_ram",
      "bytes": ${MEM_BYTES},
      "alignment": 64,
      "local": true,
      "owner": "bench-${label}"
    }
  ],
  "interconnects": [
    {
      "id": "link:0",
      "from": "unit:0",
      "to": "host:0",
      "mechanism": "host_memcpy",
      "local": true
    }
  ],
  "queues": [
    {
      "id": "queue:0",
      "depth": 4,
      "policy": "fifo"
    }
  ],
  "scheduling": {
    "policy": "fifo",
    "isolation": "process-local"
  }
}
EOF

  sample=1
  while [ "$sample" -le "$SAMPLES" ]; do
    raw="$OUT/raw/${label}-${sample}.json"
    "$AVANT_BIN" hardware execute \
      --spec "$spec" \
      --operation "$operation" \
      --dtype "$dtype" \
      --matrix-size "$size" \
      --threads "$THREADS" \
      --json > "$raw" 2>"$OUT/raw/${label}-${sample}.err" ||
      fail "execution failed for $label sample $sample (see $OUT/raw/${label}-${sample}.err)"
    python3 - "$raw" "$OUT/samples.csv" "$label" "$operation" "$dtype" \
      "$kind" "$backend" "$THREADS" "$size" "$sample" <<'PY'
import json
import sys

raw, csv_path, label, operation, dtype, kind, backend, threads, size, sample = sys.argv[1:]
with open(raw, encoding="utf-8") as handle:
    report = json.load(handle)
if not report.get("succeeded"):
    raise SystemExit(f"benchmark: {label} sample {sample} did not succeed")
row = [
    label, operation, dtype, kind, backend, threads, size, sample,
    report["wall_time_us"], report["cpu_time_us"], report["checksum"],
    report["node_count"], report["memory"]["peak_bytes"],
]
with open(csv_path, "a", encoding="utf-8") as handle:
    handle.write(",".join(str(value) for value in row) + "\n")
PY
    sample=$((sample + 1))
  done
}

for size in $SIZES; do
  run_case matmul uint64 matrix cpu-matmul "$size"
  run_case matmul f64 matrix cpu-kernel "$size"
  run_case attention f64 tensor cpu-kernel "$size"
  run_case layer_norm f64 tensor cpu-kernel "$size"
  run_case reduce_sum f64 reduction cpu-kernel "$size"
  run_case transpose f64 transform cpu-kernel "$size"
done

python3 - "$OUT/samples.csv" > "$OUT/summary.txt" <<'PY'
import csv
import statistics
import sys

with open(sys.argv[1], encoding="utf-8", newline="") as handle:
    rows = list(csv.DictReader(handle))
if not rows:
    raise SystemExit("benchmark: no samples were recorded")

groups = {}
for row in rows:
    key = (row["label"], row["operation"], row["dtype"], row["backend"],
           row["threads"], row["matrix_size"])
    groups.setdefault(key, []).append(int(row["wall_time_us"]))

print("label,operation,dtype,backend,threads,matrix_size,samples,min_us,median_us,max_us")
for key in sorted(groups):
    samples = groups[key]
    values = list(key) + [
        str(len(samples)),
        str(min(samples)),
        str(int(statistics.median(samples))),
        str(max(samples)),
    ]
    print(",".join(values))
PY

printf '%s\n' "Benchmark artifacts: $OUT"
cat "$OUT/summary.txt"
