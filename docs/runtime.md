# CPU execution runtime

**Status:** implemented for the built-in `cpu-matmul` workload. The runtime now has explicit
lifecycle states, cooperative cancellation, a real timeout, process-local reservations and host
memory accounting. GPU, device memory and distributed execution remain unavailable. The
execution report identifies `cpu:0`, `cpu-matmul` and `physical` provenance.

## 1. Lifecycle

```text
Runtime::create()
  -> discover_cpu() effective snapshot
  -> HostMemoryEngine::create(effective_available)
  -> execute(request[, stop_token])
       -> validate workload, matrix size, threads and memory
       -> acquire a process-local reservation (RAII)
       -> allocate matrices through HostMemoryEngine
       -> start workers with a shared stop_token
       -> join all workers
       -> completed | cancelled | timed_out
       -> release allocation and reservation on every path
  -> shutdown()
```

There are no detached workers. A worker that observes a stop request returns from its row
range; the caller joins every worker before touching the result buffers or releasing memory.

## 2. Request

| Field | Meaning | Default |
| --- | --- | --- |
| `workload` | Only `cpu-matmul` is implemented | `cpu-matmul` |
| `matrix_size` | Square matrix dimension, 2..2048 | 128 |
| `threads` | Worker threads, bounded by effective CPU | 1 |
| `ram_bytes` | Requested memory; `0` means estimate | 0 |
| `timeout_ms` | Cooperative timeout; `0` disables it | 0 |

The working set is `3 * matrix_size^2 * sizeof(uint64_t)`. A request below that estimate, above
effective memory, or above effective CPU capacity is rejected before workers start. A 500
millicore quota allows one worker thread but records `effective_cpu_cores = 0.5`; it does not
pretend the quota is a full core.

## 3. Report

`avant.execution/v1` now includes additive fields:

- `state`: `running`, `completed`, `cancelled`, `timed_out` or `failed`;
- `termination_reason`: `completed`, `cancellation` or `timeout`;
- `effective_cpu_cores` and `cpu_limit_source`;
- `reservation`: `acquired`, `scope` (`process-local`), `cpu_cores`, `memory_bytes`;
- `memory`: `domain` (`host_ram`), `current_bytes`, `peak_bytes`;
- `timeout_ms`, `cancelled`, `timed_out`.

The original fields (`succeeded`, checksum, timings, utilization, peak RSS, reasons and warnings)
remain. Consumers that ignore unknown fields keep working.

## 4. Cancellation and timeout

- Cancellation uses `std::stop_token`/`std::stop_source`.
- The timeout starts a timer thread that requests the same cooperative stop; it does not detach
  the workers or return while computation continues.
- The runtime joins workers before returning a cancellation or timeout report.
- A timeout does not fail the call. It emits a valid execution report with
  `timed_out: true`, `state: timed_out` and `termination_reason: timeout`.
- Partial results do not receive a checksum.

## 5. Reservations

`ReservationBook::process_wide()` is a process-local accounting scope:

- it prevents conflicting executions in the same process;
- it rejects CPU or memory requests above effective capacity;
- `ReservationLease` releases on success, failure, cancellation and timeout;
- it is **not** a machine-wide lease and must not be advertised as one.

The legacy `Runtime::execute` path acquires this lease. The tensor-graph path
does not; its report says `reservation.acquired: false` and emits an advisory
warning instead of claiming a reservation.

A future node daemon may provide an authoritative shared reservation service.

## 6. API

C++:

```cpp
#include "avant/runtime/execution.hpp"

avant::DeviceExecutionRequest request;
request.matrix_size = 256;
request.threads = 2;
request.timeout_ms = 30000;
auto report = avant::execute_device(device, request);
```

Python:

```python
import avant

runtime = avant.Runtime(architecture)
report = runtime.execute_benchmark(
    operation="matmul", dtype="uint64", matrix_size=256,
    threads=2, timeout_ms=30000,
)
```

A timeout, cancellation or failure is reported through `StatusCode` and the
execution report. The C ABI maps the same statuses to `avant_status` values.

## 7. Known limits

- The CPU runtime is process-local and single-node.
- The legacy `cpu-matmul` workload is deterministic. Tensor operation graphs are executed by the construction runtime and reported as `avant.workload-execution/v1`.
- No artifact loader, GPU, device memory, profiler, distributed scheduler or daemon.
- Peak RSS is an OS process measurement; it is not a cgroup or GPU metric.
