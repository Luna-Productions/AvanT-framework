# Reproducible CPU benchmarks

`benchmarks/run.sh` measures the real CPU reference path. It does not synthesize
numbers and it does not claim portable performance.

The harness records:

- AvanT version and git commit;
- host OS, architecture, compiler and build path;
- measured effective CPU and memory from `avant doctor --json`;
- requested and clamped thread count;
- raw `avant.execution/v1` or `avant.workload-execution/v1` JSON per sample;
- a CSV summary with minimum, median and maximum wall time.

## Run

Build first, then run:

```bash
cmake --preset release
cmake --build --preset release
./benchmarks/run.sh
```

Override the binary, sample count, thread count or matrix sizes:

```bash
AVANT_BIN=./build/dev/avant \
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
| `matmul` / `uint64` | legacy `cpu-matmul` runtime | Deterministic baseline |
| `matmul` / `f64` | `cpu-kernel` graph | Tensor-kernel matrix path |
| `attention` / `f64` | `cpu-kernel` graph | Attention kernel and graph overhead |
| `layer_norm` / `f64` | `cpu-kernel` graph | Normalization kernel |
| `reduce_sum` / `f64` | `cpu-kernel` graph | Reduction unit path |
| `transpose` / `f64` | `cpu-kernel` graph | Transform unit path |

Each case runs at the configured sizes (default `64`, `128`, `256`). The first
sample is not discarded automatically; use a separate warm-up run or increase
`AVANT_BENCH_SAMPLES` when comparing changes.

The `matmul` and `attention` cases exercise the typed, cache-friendly kernels.
`attention` parallelizes over query rows, so it uses the requested thread budget
even when the batch dimension is one.

## Interpretation rules

- Compare only samples from the same host, compiler, build type and thread
  count.
- Use the median, and report the spread. A single run is an anecdote.
- Include construction and graph overhead when comparing CLI wall time.
- Do not describe a CPU result as accelerator evidence.
- A software GPU result is CPU execution with `software_emulation: true`.
- Do not publish a performance guarantee from one machine.
