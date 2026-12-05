# Hardware discovery

**Status:** Linux effective-capacity discovery is implemented and tested with cgroup fixtures.
macOS and Windows native branches are implemented but were not executed in the Linux development
environment. Do not treat the macOS or Windows branches as verified until their CI jobs pass on
the corresponding runners.

## 1. Capacity layers

AvanT keeps four layers separate:

| Layer | CPU field | Memory field | Meaning |
| --- | --- | --- | --- |
| Physical host | `logical_cores` | `host_memory.total_bytes` | Online CPUs and physical RAM |
| Host availability | - | `host_memory.available_bytes` | OS snapshot, not a promise |
| Process affinity | `affinity_cores` | - | CPUs this process may run on |
| Effective quota | `effective_cores` | `host_memory.effective_*` | cgroup or RLIMIT constraint |

`effective_cores` is a `double`. A 500 millicore quota is `0.5`; it is never rounded up to one
core. The planner compares integer core requests against this fractional value.

## 2. Linux sources

| Source | Use |
| --- | --- |
| `/proc/self/cgroup` | cgroup v1 controller paths or cgroup v2 unified path |
| `/proc/self/mountinfo` | cgroup mount points, roots and controller options |
| `/proc/meminfo` | `MemTotal` and `MemAvailable` |
| `sched_getaffinity` | process CPU affinity mask |
| `<cgroup>/cpuset.cpus.effective` | effective cpuset (v2) |
| `<cgroup>/cpuset.cpus` | cpuset (v1) |
| `<cgroup>/cpu.max` | v2 quota and period |
| `<cgroup>/cpu.cfs_quota_us` | v1 quota |
| `<cgroup>/cpu.cfs_period_us` | v1 period |
| `<cgroup>/memory.max` | v2 memory limit |
| `<cgroup>/memory.current` | v2 current usage |
| `<cgroup>/memory.limit_in_bytes` | v1 memory limit |
| `<cgroup>/memory.usage_in_bytes` | v1 current usage |

The parser resolves nested cgroup paths against the mount root, so a container inside another
container uses the applicable path instead of assuming `/sys/fs/cgroup/cpu.max`.

## 3. Rules

1. Host capacity and effective capacity are both reported.
2. A cgroup limit below host capacity becomes the effective limit.
3. If a limit is known but current usage is not, effective availability is unknown (`0` with
   `available_known: false`), never the host's free memory.
4. An unlimited v1 `memory.limit_in_bytes` near `2^63` is treated as unlimited.
5. `memory.max` and `cpu.max` values of `max` are unlimited.
6. Numeric zero CPU and memory limits are real zero limits, not "unlimited".
7. `-1` v1 CPU quota is unlimited.
8. Provenance is preserved in `cpu_limit_source`, `affinity_source` and `limit_source`.

## 4. Platform status

| Platform | CPU | Memory | Verification |
| --- | --- | --- | --- |
| Linux | `sysconf`, affinity, cgroup quota | `/proc/meminfo`, cgroup v1/v2 | Unit fixtures and local run |
| macOS | `hw.logicalcpu` | `hw.memsize`, `host_statistics64`, `RLIMIT_AS` | CI job, not yet run here |
| Windows | `GetSystemInfo`, `GetProcessAffinityMask` | `GlobalMemoryStatusEx` | CI job, not yet run here |

Windows affinity is reported from `GetProcessAffinityMask`. Job-object memory and CPU-rate
limits are not queried in this build because a process cannot obtain its job handle through a
portable public API; the report leaves those limits at host capacity rather than inventing them.

## 5. Tests

- `test_cgroup_parsing` covers v1/v2 layout resolution, fractional quotas, unlimited values,
  cpuset ranges and memory limits.
- `test_cpu_and_capabilities` checks that effective capacity is positive, bounded by host
  capacity, and carries provenance.
- Platform integration tests are expected to run in the macOS and Windows CI jobs. A skipped or
  unavailable runner is not evidence that discovery works.
