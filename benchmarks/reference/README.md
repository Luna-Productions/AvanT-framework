# AvanT CPU reference baseline

**Status:** first published baseline, 2026-12-11. This is one host, one
compiler and one build type. It is evidence, not a portable performance
guarantee.

## Reference workloads

The reference suite is deliberately small and fixed. It uses the existing
`avant.bench/v1` harness and the AHNR CPU path; it does not invent a workload
or synthesize a ratio.

| Case | Operation | Dtype | Size | Path |
| --- | --- | --- | --- | --- |
| `matmul-uint64-128` | `matmul` | `uint64` | 128 x 128 | AHNR CPU machine, `cpu-matmul` runtime |
| `matmul-f64-128` | `matmul` | `f64` | 128 x 128 | AHNR CPU machine, `cpu-kernel` graph |
| `attention-f64-128` | `attention` | `f64` | 128 | tensor graph |
| `layer_norm-f64-128` | `layer_norm` | `f64` | 128 | tensor graph |
| `reduce_sum-f64-128` | `reduce_sum` | `f64` | 128 | reduction graph |
| `transpose-f64-128` | `transpose` | `f64` | 128 | transform graph |

The matrix size is the harness's square matrix dimension. The graph cases use
the same dimension for their generated tensor shape.

## Baseline host

| Item | Value |
| --- | --- |
| Host | Debian GNU/Linux 13 (trixie), x86_64 |
| Kernel | Linux 6.8.0 |
| CPU | AMD EPYC 9B14, 4 logical CPUs visible, 2 cores, 2 threads/core |
| Memory | 15 GiB visible |
| Compiler | GCC 14.2.0 (`c++ (Debian 14.2.0-19)`) |
| Build | Release, Ninja, `build/perf` |
| Threads | 1 and 4 |
| Warm-up | 2 executions per case per run |
| Samples | 5 measured executions per case per run |
| Runs | 3 independent runs (15 measured samples per case) |

This host is itself virtualized (KVM hypervisor). The CPU model and visible
topology are recorded, but results are not a claim about bare-metal EPYC
performance.

## Command

```bash
cmake -S . -B build/perf -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DAVANT_BUILD_TESTS=OFF \
  -DAVANT_BUILD_PYTHON=OFF \
  -DAVANT_BUILD_BENCHMARKS=ON \
  -DAVANT_INSTALL_NATIVE=OFF
cmake --build build/perf --target avant_bench -j

for run in 1 2 3; do
  AVANT_BENCH_BIN="$PWD/build/perf/avant_bench" \
  AVANT_BENCH_SAMPLES=5 \
  AVANT_BENCH_WARMUP=2 \
  AVANT_BENCH_THREADS=1 \
  AVANT_BENCH_SIZES=128 \
  ./benchmarks/run.sh \
    "$PWD/benchmarks/reference/2026-12-11-linux-x86_64/run-$run"
done
```

The four-thread data is the same command with
`AVANT_BENCH_THREADS=4` and output under `threads-4/run-N`.

## Results

All times are wall-clock microseconds. `median` is the median of all 15
measured samples. Raw per-sample JSON and the per-run CSVs are committed beside
this file.

### One thread

| Case | min | median | max |
| --- | ---: | ---: | ---: |
| `attention-f64-128` | 2117 | 2159 | 2511 |
| `layer_norm-f64-128` | 399 | 415 | 480 |
| `matmul-f64-128` | 631 | 666 | 957 |
| `matmul-uint64-128` | 1550 | 1585 | 2371 |
| `reduce_sum-f64-128` | 372 | 393 | 445 |
| `transpose-f64-128` | 290 | 298 | 324 |

### Four threads

| Case | min | median | max |
| --- | ---: | ---: | ---: |
| `attention-f64-128` | 1146 | 1165 | 1645 |
| `layer_norm-f64-128` | 413 | 436 | 475 |
| `matmul-f64-128` | 574 | 614 | 1216 |
| `matmul-uint64-128` | 992 | 1006 | 1031 |
| `reduce_sum-f64-128` | 371 | 392 | 481 |
| `transpose-f64-128` | 284 | 298 | 321 |

Observed medians, not targets:

- `matmul uint64` is about 1.58x faster at 4 threads than at 1 thread.
- `attention` is about 1.85x faster at 4 threads.
- `matmul f64`, `layer_norm`, `reduce_sum` and `transpose` show little or no
  scaling at this small size; per-execution overhead dominates.
- The largest observed max/min spread is on `matmul-uint64` at 1 thread
  (2371 / 1550 = 1.53x). Do not compare single samples.

## Files

```text
2026-12-11-linux-x86_64/
  environment.txt        baseline host, compiler, samples, warm-up
  summary.csv            1-thread aggregate over 3 runs
  run-1/ ... run-3/      per-run environment, samples.csv, summary.csv, raw/
  threads-4/
    environment.txt
    summary.csv          4-thread aggregate over 3 runs
    run-1/ ... run-3/
```

`benchmarks/results/` remains ignored for exploratory runs. The
`benchmarks/reference/` tree is committed so the published numbers can be
checked against their raw samples.

## Target ratio

No target ratio is proposed. One virtualized x86_64 host and one workload size
cannot define a meaningful target. A target would need at least:

- a bare-metal or otherwise named reference host;
- repeat runs on a second host and a second compiler;
- a larger size that is not dominated by per-execution overhead;
- an explicit statement of whether the target is latency, throughput, or
  scaling efficiency.

Until then, use the medians and spread above as the baseline, not as a
guarantee.
