# Host memory engine

**Status:** the host-memory domain is implemented and used by the CPU runtime. Pinned host,
device, unified and peer memory remain unavailable.

## 1. Domains

| Domain | Status | Allocation path |
| --- | --- | --- |
| `host_ram` | Implemented | Aligned host allocation with accounting |
| `pinned_host` | Unavailable | No page-locking implementation |
| `device_memory` | Unavailable | No GPU backend; host RAM is not substituted |
| `unified_memory` | Unavailable | No unified allocator |
| `peer_memory` | Unavailable | No peer allocator |

## 2. Ownership and accounting

`HostMemoryEngine` owns a shared accounting state:

- `limit_bytes` from the effective memory snapshot;
- `current_bytes` for live allocations;
- `peak_bytes` for the high-water mark;
- `allocation_count` for diagnostics.

`HostAllocation` is move-only and RAII. Destruction returns bytes to the engine and frees the
aligned block. A moved-from allocation is empty. There is no double-free path through the public
API.

## 3. Safety rules

- Zero-size allocations are rejected.
- Alignment must be a power of two and at most 4096 bytes.
- `current + requested` is checked with an overflow-safe subtraction.
- The limit is checked before the allocator is called.
- `std::bad_alloc` is converted to `resource_exhausted`.
- The CPU runtime allocates all three matrices through this engine, so there is one accounting
  path instead of separate vector-based bookkeeping.

## 4. Runtime integration

The runtime reports:

- `memory.domain`: `host_ram`;
- `memory.current_bytes`: live allocation bytes at report time;
- `memory.peak_bytes`: engine high-water mark.

The report does not claim that peak RSS equals engine accounting. `peak_rss_bytes` remains a
process-level OS measurement; the engine fields are allocation accounting.

## 5. Unavailable domains

The fabric reports pinned, device, unified and peer pools with `available: false` and zero
capacity. A future backend must implement allocation, accounting, cleanup and tests before
changing those fields.
