# Reproducible CPU benchmarks

`benchmarks/run.sh` measures the real CPU reference path through the AHNR
engine. It does not synthesize numbers and it does not claim portable
performance.

The harness records:

- AvanT version and git commit;
- host OS, architecture, compiler and build path;
- measured effective CPU and memory from `avant.capabilities/v1`;
- requested and clamped thread count;
- raw `avant.bench/v1` documents with per-sample `avant.execution/v1` reports;
- a CSV summary with minimum, median and maximum wall time.

## Build

The benchmark binary is not installed and is off by default:

```bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
  -DAVANT_BUILD_BENCHMARKS=ON
cmake --build build/release --target avant_bench
```

## Run

```bash
./benchmarks/run.sh
```

Override the binary, sample count, thread count or matrix sizes:

```bash
AVANT_BENCH_BIN=./build/dev/avant_bench \
AVANT_BENCH_SAMPLES=3 \
AVANT_BENCH_THREADS=2 \
AVANT_BENCH_SIZES="64 128" \
./benchmarks/run.sh benchmarks/results/local-dev
```

Results are written under `benchmarks/results/`, which is ignored by git. Commit
only the harness, not machine-specific results.

## Cases

| Case | Path | Purpose |
| --- | --- | --- |
| `matmul` / `uint64` | AHNR CPU machine, `cpu-matmul` runtime | Deterministic baseline |
| `matmul` / `f64` | AHNR CPU machine, `cpu-kernel` graph | Tensor-kernel matrix path |
| `attention` / `f64` | AHNR CPU machine | Attention kernel and graph overhead |
| `layer_norm` / `f64` | AHNR CPU machine | Normalization kernel |
| `reduce_sum` / `f64` | AHNR CPU machine | Reduction unit path |
| `transpose` / `f64` | AHNR CPU machine | Transform unit path |

Each case runs at the configured sizes (default `64`, `128`, `256`). The first
sample is not discarded automatically; use a separate warm-up run or increase
`AVANT_BENCH_SAMPLES` when comparing changes.

## Interpretation rules

- Compare only samples from the same host, compiler, build type and thread
  count.
- Use the median, and report the spread. A single run is an anecdote.
- Include AHNR validation and construction overhead in the measured run.
- Do not describe a CPU result as accelerator evidence.
- A software GPU result is CPU execution with `software_emulation: true`.
- Do not publish a performance guarantee from one machine.
