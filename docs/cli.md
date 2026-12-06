# AvanT CLI

The `avant` binary is the supported command-line surface for measured capability discovery,
logical fabric and artificial-device inspection, hardware-profile validation, planning and CPU
execution.

## Install

Install without cloning the repository with npm:

```bash
npx avant-framework doctor
npm install -g avant-framework
```

The npm package is a launcher for the native executable and installs one
platform-specific optional dependency. Or use the shell installer:

```bash
curl -fsSL https://raw.githubusercontent.com/Luna-Productions/AvanT-framework/main/install.sh | sh
```

The installer prefers a prebuilt release and falls back to a source tarball with a
Release CMake build. See [install.md](install.md) for version pinning, prefixes,
verification, uninstall, release assets and checksums. See
[distribution.md](distribution.md) for the npm package family and platform matrix.

Build from a checkout with CMake:

```bash
cmake --preset dev
cmake --build --preset dev
./build/dev/avant --help
```

Add `build/dev` to `PATH`, or install with `cmake --install build/dev --prefix /usr/local`.

## Commands

| Command | Purpose |
| --- | --- |
| `avant doctor` | Report measured host CPU, host RAM and backend availability. |
| `avant fabric` | Report logical AI pools, memory domains, adapters and boundaries. |
| `avant fabric create --spec FILE\|-` | Apply an `avant.hardware/v1` definition of bounded logical or simulated pools. |
| `avant hardware` | Report artificial devices, memory domains, backends and operations (`avant.device/v1`). |
| `avant hardware --spec FILE\|-` | Show the device view of an `avant.hardware/v1` definition. |
| `avant hardware profiles` | List the versioned hardware profile registry (`avant.profile/v1`). |
| `avant hardware operations` | List implemented CPU tensor operations (`avant.operations/v1`). |
| `avant hardware components` | List processing-unit kinds and execution semantics (`avant.components/v1`). |
| `avant hardware build --profile ID` | Validate a profile and overrides into a device configuration (`avant.build/v1`). |
| `avant hardware build --profile-file FILE\|-` | Validate a declarative `avant.profile/v1` document. |
| `avant hardware construct --spec FILE\|-` | Compile an `avant.architecture/v1` composition (`avant.compiled/v1`). |
| `avant hardware compile --spec FILE\|-` | Alias for `construct`. |
| `avant hardware execute --spec FILE\|-` | Compile, register and execute one workload. Emits `avant.execution/v1` for the legacy matrix path or `avant.workload-execution/v1` with `--workload`. |
| `avant hardware transfer --spec FILE\|- --from ID --to ID` | Measure and verify a host-memory transfer over a compiled interconnect (`avant.transfer/v1`). |
| `avant evolve` | Generate, construct, measure and compare artificial architectures (`avant.evolution/v1`, experimental). |
| `avant plan` | Evaluate a workload, operation, framework and CPU/RAM/GPU request, or a `avant.request/v1` document. |
| `avant run` | Execute the deterministic `cpu-matmul` workload with optional timeout and report measurements. |
| `avant --logo` | Print the monochrome ASCII AvanT mark and exit. |
| `avant completion` | Print bash, zsh or fish completion. |
| `avant help [command]` | Show command help. |
| `avant version` | Print the framework version; `--json` emits `avant.version/v1`. |

Data commands (`doctor`, `fabric`, `hardware`, `evolve`, `plan`, `run` and `version`) accept `--json` or
`--format json`. `help` and `completion` are text-only and reject `--json` so
machine-readable callers never receive a shell script or prose. Text output is
the default. All CLI output is monochrome: headings, status values, tables and
errors use no ANSI color. `--no-color` and `NO_COLOR` remain accepted for
compatibility. JSON output never contains ANSI color.

The interactive entry point (`avant` with no command) prints the AvanT ASCII mark
when stdout is a terminal. The mark is also available explicitly with `avant
--logo`; it is never printed for subcommands, JSON output, pipes or automated
execution. The standard mark is 17 lines and the compact mark is 9 lines for
narrow terminals.

## Examples

```bash
avant
avant --logo
avant doctor
avant fabric --json | jq .schema
avant fabric create --spec tests/fixtures/hardware-v1.json --json | jq .
cat tests/fixtures/hardware-v1.json | avant fabric create --spec - --json
avant hardware
avant hardware --json | jq '.devices[] | {id, state, executable}'
avant hardware --spec tests/fixtures/hardware-v1.json --json
avant hardware profiles --json | jq '.profiles[].id'
avant hardware operations --json | jq '.operations[].id'
avant hardware components --json
avant hardware build --profile inference --json
avant hardware build --profile-file tests/fixtures/profile-v1.json --json
cat tests/fixtures/profile-v1.json | avant hardware build --profile-file - --json
avant hardware construct --spec tests/fixtures/architecture-cpu-v1.json --json
avant hardware execute --spec tests/fixtures/architecture-cpu-v1.json --matrix-size 32 --json
avant hardware execute --spec tests/fixtures/architecture-software-gpu-v1.json --matrix-size 32
avant hardware execute --spec tests/fixtures/heterogeneous-architecture.json \
  --workload tests/fixtures/workload-attention.json --memory-space tensor:0 --threads 2 --json
cat tests/fixtures/architecture-cpu-v1.json | avant hardware execute --spec - --json
avant hardware transfer --spec tests/fixtures/architecture-memory-transfer.json \
  --from host:0 --to host:1 --bytes 4096 --json
avant evolve --workload inference --matrix-size 128
avant evolve --workload inference --matrix-size 128 --json | jq '.recommended_candidate'
avant evolve --workload attention --operation attention --dtype f64 --matrix-size 64
avant evolve --matrix-size 64 --max-candidates 6 --thread-options 1,2,4 \
  --unit-options 1,2 --queue-depths 1,4 --json
avant evolve --matrix-size 64 --no-software-gpu --no-parallel --json
avant hardware build --profile training --json
avant plan --cpu-cores 4 --ram-gb 16
avant plan --cpu-cores 2 --ram-mb 512 --workload cpu-matmul --operation matmul --framework native-cli
avant plan --cpu-cores 2 --ram-mb 512 --json
avant plan --cpu-cores 2 --ram-mb 512 --gpu-count 1 --vram-mb 1024
avant plan --request tests/fixtures/request-v1.json --json
avant plan --request=tests/fixtures/request-v1.json --json
cat tests/fixtures/request-v1.json | avant plan --request - --json
avant run --matrix-size 256 --threads 2 --json
avant version --json
avant run --matrix-size 2048 --threads 2 --timeout-ms 30000 --json
avant completion bash > /etc/bash_completion.d/avant
```

`plan` exits `0` for a feasible request and `2` for an infeasible request. A GPU request is
infeasible in this milestone because no accelerator backend is compiled in. It is never silently
mapped to CPU. `--operation` defaults to `matmul`; unknown operations are infeasible and
explain that no kernel is registered.

The supported workloads are `cpu-matmul` and `cpu-tensor`; the supported framework adapter is
`native-cli`.
Unsupported values are infeasible and explain what is missing. A feasible plan reports the selected
device, backend and effective capacity; it is still advisory and creates no reservation.

`--request FILE`, `--request=FILE` and `--request -` (stdin) read a versioned
`avant.request/v1` document. A request document cannot be combined with
`--workload`, `--operation`, `--framework` or any explicit resource option. Malformed JSON, a
wrong schema version, duplicate keys, missing fields, fractional CPU cores and
non-positive values are rejected with exit code `64`.

`plan` rejects zero-sized RAM requests, duplicate options and unknown options
before it measures the host. `run` applies the same duplicate-option checks and
rejects zero-sized `--ram-mb` values.

`hardware` reports `cpu:0` as an executable device backed by the measured CPU and `gpu:0` as an
unavailable device with zero capacity. `hardware profiles` lists `general`, `inference`,
`training` and `fine-tuning`. `hardware build` applies a profile and optional overrides. It exits
`0` for a feasible configuration, `2` when the measured backends cannot support it, and `64` for
invalid usage or an unknown profile. `training` and `fine-tuning` are rejected because no GPU
backend exists. `--profile-file` reads one `avant.profile/v1` document with a `profile` object
containing `id`, `category` and `requirements`; it cannot be combined with `--profile`. A
successful build is a configuration, not a reservation or execution.

`hardware construct` compiles an `avant.architecture/v1` document into a validated
composition of processing units, memory spaces, interconnects and queues. It emits
`avant.compiled/v1` and exits `0` when the composition is executable, `2` when a requested
capability is unavailable, and `64` for an invalid document. A compiled device is
`configured`, not operational. `hardware execute` also registers the device and runs one
real workload; a successful execution moves it to `available` and reports the selected
processing unit, queue, memory space, backend and execution class. With `--workload FILE|-`,
it parses an `avant.workload/v1` graph and emits `avant.workload-execution/v1`; with
`--memory-space ID` it selects a host-backed memory space such as `tensor:0`;
without it, the runtime chooses the first host-backed space whose connected units
support every unplaced node in the graph. A node may also declare `unit` and
`memory_space`; the runtime honors that affinity and performs a measured host
copy over the declared interconnect when an input comes from another space.
Independent nodes run dependency-ready within `--threads`; the report records
`scheduler`, `max_active_nodes` and each node's `worker_threads`.
A `software_gpu` composition executes through the CPU backend and reports
`software_emulation: true`; it is never presented as physical GPU acceleration.
`hardware transfer` performs a bounded host-memory copy over a compiled interconnect,
returns measured duration and bandwidth, and verifies the destination bytes before
reporting `verified: true`. A missing or non-host interconnect is rejected. See
[construction-engine.md](construction-engine.md) and
[compute-engine.md](compute-engine.md).

`evolve` analyzes the requested workload against measured local capacity, generates a bounded
rule-based architecture space, constructs each candidate, executes every executable candidate
and recommends the fastest measured result. `--max-candidates`, `--thread-options`,
`--unit-options` and `--queue-depths` bound the mutation space; `--no-parallel`,
`--no-software-gpu`, `--no-wide` and `--no-hierarchical` remove candidate families. It emits
`avant.evolution/v1` with `maturity: experimental`, the requested `search` space, per-candidate
`mutation` labels, real wall-time and checksum evidence, candidate rejection reasons,
bottlenecks, recommendations, limitations, a separate `selection` object and an explicit
approval gate (`requires_user_approval: true`, `applied: false`). It exits `0` when a
recommendation is produced, `2` when none is executable, and `3` when execution was attempted
but none succeeded. It never labels a CPU-backed software GPU as physical acceleration. See
[evolution-engine.md](evolution-engine.md).

`fabric --spec FILE|-` and `fabric create --spec FILE|-` apply an
`avant.hardware/v1` definition. CPU and host-memory entries must name a measured
parent and are bounded by its remaining availability. Accelerator and non-host
memory entries must use `source: simulated`; they expose declared units or bytes
but remain unavailable. The report marks created pools with `artificial: true`
and `parent_id`, and records the applied schema in `definition`. Capacity
overcommit exits `2`; malformed or semantically invalid definitions exit `64`.

`run --timeout-ms N` uses cooperative cancellation. A timeout or cancellation still emits a valid
`avant.execution/v1` report with `succeeded: false`, `state: timed_out` or `cancelled`, and exit
code `3`. A timeout does not leave workers running in the background.

## Machine-readable errors

With `--json`, failures are written to stderr as `avant.error/v1`:

```json
{
  "schema": "avant.error/v1",
  "command": "plan",
  "code": "usage",
  "message": "plan requires --cpu-cores and one of --ram-gb or --ram-mb"
}
```

`avant.plan/v1` request objects include `workload`, `operation` and `framework`; decisions include
a `capacity` object and feasible decisions include `selected_backend`. `avant.execution/v1`
includes lifecycle, reservation, memory, `device_id`, `backend` and `provenance` fields. For
compiled-device execution it also includes `device_kind`, `execution_class`, `queue_id`,
`processing_unit`, `memory_space` and `software_emulation`. These are additive fields.

Successful JSON payloads retain their existing contracts:

- `avant.capabilities/v1` from `doctor`
- `avant.fabric/v1` from `fabric` (including applied `avant.hardware/v1` definitions)
- `avant.device/v1` from `hardware`
- `avant.profile/v1` from `hardware profiles`
- `avant.operations/v1` from `hardware operations`
- `avant.components/v1` from `hardware components`
- `avant.build/v1` from `hardware build`
- `avant.compiled/v1` from `hardware construct` / `hardware compile`
- `avant.execution/v1` from `hardware execute`
- `avant.workload-execution/v1` from `hardware execute --workload`
- `avant.transfer/v1` from `hardware transfer`
- `avant.evolution/v1` from `evolve`
- `avant.plan/v1` from `plan`
- `avant.execution/v1` from `run`
- `avant.version/v1` from `version` (or the global `--version --json`)

## Exit codes

| Code | Meaning |
| --- | --- |
| `0` | Success; a plan is feasible or an evolution candidate was selected. |
| `2` | Infeasible, resource-limited or no architecture candidate was executable; no reservation was created. |
| `3` | Execution failed, was cancelled, timed out, or evolution attempted execution but no candidate succeeded. |
| `64` | Invalid usage. |
| `70` | Internal failure. |

## Boundaries

The CLI reports what the build measures. It does not create physical capacity, invent GPU or VRAM
values, or claim framework compatibility that is not implemented. `avant.hardware/v1` creates
bounded logical slices and explicitly simulated pools; it does not make them physical. A feasible
plan or build is an advisory decision over a snapshot; it is not a reservation or a running
workload. The GPU device is present but unavailable until a real backend executes a test operation.
