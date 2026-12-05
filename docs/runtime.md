# CPU execution runtime

**Status:** implemented in 0.2.0 for the built-in `cpu-matmul` workload; unchanged in 0.3.0.

The runtime is deliberately small. It proves the execution boundary without claiming GPU,
device-memory or distributed capability.

## 1. Lifecycle

```text
Runtime::create()
  -> discover_cpu() snapshot
  -> execute(request)
       -> validate workload, matrix size, threads and RAM
       -> allocate three uint64 matrices
       -> run row-partitioned matrix multiplication on std::thread workers
       -> join, measure, checksum
  -> shutdown()
```

`create()` fails closed if CPU or host memory discovery fails. `execute()` revalidates every
request against the snapshot taken at creation. The snapshot is not a reservation: another
process can consume the capacity before the allocation succeeds.

## 2. Request

| Field | Meaning | Default |
| --- | --- | --- |
| `workload` | Only `cpu-matmul` is implemented | `cpu-matmul` |
| `matrix_size` | Square matrix dimension, 2..2048 | 128 |
| `threads` | Worker threads, 1..logical cores | 1 |
| `ram_bytes` | Requested working set; `0` means estimate | 0 |

The estimated working set is `3 * matrix_size^2 * sizeof(uint64_t)`. A non-zero `ram_bytes`
below that estimate is rejected with `resource_exhausted`. A working set larger than measured
available host memory is rejected before allocation.

## 3. Report

`avant.execution/v1` records:

- workload, matrix size and requested threads;
- logical cores and estimated working set;
- deterministic checksum;
- wall time and process CPU time;
- normalized thread utilization (0..100);
- peak RSS on Linux;
- explicit reasons and warnings.

The checksum is computed from the result matrix. The workload is deterministic for a given
matrix size, so two runs with different thread counts produce the same checksum.

## 4. What the numbers mean

| Metric | Meaning | What it is not |
| --- | --- | --- |
| `wall_time_us` | Elapsed monotonic time for the execution | A benchmark score |
| `cpu_time_us` | Process CPU time from `std::clock()` | Per-core hardware counters |
| `thread_utilization_percent` | `cpu_time / (wall_time * threads)` capped at 100 | GPU or host telemetry |
| `peak_rss_bytes` | `getrusage(RUSAGE_SELF).ru_maxrss` on Linux | Container or cgroup limit |
| `working_set_bytes` | Three matrices plus vector overhead | Guaranteed allocator behavior |

## 5. CLI

```bash
avant run
avant run --matrix-size 256 --threads 2
avant run --matrix-size 256 --threads 2 --ram-mb 64 --json
```

Exit codes:

| Code | Meaning |
| --- | --- |
| `0` | Execution completed |
| `2` | Request is infeasible or resource-limited |
| `3` | Execution failed after acceptance |
| `64` | Invalid CLI usage |
| `70` | Internal initialization failure |

## 6. Known limits

- No cancellation token or timeout yet.
- No reservation lease; validation is against a snapshot.
- No execution artifact format; the workload is built in.
- No GPU, device memory, profiler, distributed scheduler or builder.
- Linux-only CPU discovery and peak RSS.
