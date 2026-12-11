# Performance evidence

AvanT does not publish a portable performance number. It publishes the
methodology, the named host, the build identity and the raw samples behind a
result, so another person can repeat or reject the measurement.

## Classification

| Item | Status |
| --- | --- |
| CPU benchmark harness (`avant.bench/v1`) | **IMPLEMENTED** |
| Warm-up support (`--warmup`, `AVANT_BENCH_WARMUP`) | **IMPLEMENTED** |
| Fixed reference suite | **IMPLEMENTED** and **EXECUTED** |
| Linux x86_64 reference baseline | **EXECUTED** on one host, 3 runs, 15 samples per case |
| macOS, Windows and Linux ARM64 baselines | **NOT IMPLEMENTED** |
| Portable performance guarantee | **NOT CLAIMED** |
| Target ratio | **NOT PROPOSED** |

The reference baseline is in
[`benchmarks/reference/README.md`](../benchmarks/reference/README.md). It
includes the host identity, compiler, flags, workload definitions, warm-up,
sample count, run count and committed raw per-sample JSON.

## Reference workload set

The first baseline is intentionally small:

- `matmul` with `uint64` and `f64` at 128 x 128;
- `attention`, `layer_norm`, `reduce_sum` and `transpose` with `f64` at 128;
- 1 thread and 4 threads;
- 2 warm-up executions and 5 measured executions per case per run;
- 3 independent runs, giving 15 measured samples per case.

The path is the AHNR CPU machine. It includes AHNR validation and machine
construction overhead in the measured run. It is not accelerator evidence. A
software GPU result would still be CPU execution with
`software_emulation: true`.

## Baseline result

Host: Debian 13 x86_64, AMD EPYC 9B14 (4 visible logical CPUs, 2 cores), 15 GiB
RAM, GCC 14.2.0, Release build, Ninja. The host is itself virtualized; this is
not a bare-metal claim.

Median wall time in microseconds over 15 samples:

| Case | 1 thread | 4 threads |
| --- | ---: | ---: |
| `attention-f64-128` | 2159 | 1165 |
| `layer_norm-f64-128` | 415 | 436 |
| `matmul-f64-128` | 666 | 614 |
| `matmul-uint64-128` | 1585 | 1006 |
| `reduce_sum-f64-128` | 393 | 392 |
| `transpose-f64-128` | 298 | 298 |

The observed scaling is workload-dependent. `matmul uint64` and `attention`
improve at 4 threads; the smaller graph cases are dominated by per-execution
overhead. The spread, not only the median, is in the reference report.

## Rules

- Record host, OS, compiler, build type, flags, thread count, warm-up, sample
  count and run count every time.
- Keep raw samples. A summary ratio without raw data is not evidence.
- Compare only same-host, same-build, same-thread-count measurements.
- Use the median and report the spread. A single run is an anecdote.
- Do not describe a CPU result as accelerator evidence.
- Do not propose a target ratio until there are baseline numbers from more than
  one named host and a workload that is not dominated by fixed overhead.
