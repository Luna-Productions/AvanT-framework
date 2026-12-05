# Build guide

## Requirements

| Requirement | Version | Notes |
| --- | --- | --- |
| CMake | 3.28 or newer | Presets require 3.23+; 3.28 is the tested floor |
| C++ compiler | GCC 13+, Clang 17+ | C++23 with `std::expected`, `std::to_chars` |
| Ninja | any recent | Presets use Ninja; the Makefile generator also works |
| Python 3 | optional | Only for the end-to-end JSON schema test |

No vendor SDK is required. CUDA, ROCm and Vulkan are discovered at runtime, so
the build works on a machine with none of them.

## Preset workflow

```bash
cmake --preset debug        # Debug, warnings as errors
cmake --build --preset debug
ctest --preset debug
```

| Preset | Purpose |
| --- | --- |
| `debug` | Development. Warnings are errors. |
| `release` | Optimized build with the same warning policy. |
| `asan` | Address + undefined-behaviour sanitizers. |
| `tsan` | Thread sanitizer (used once the scheduler lands). |

Run the probe:

```bash
./build/debug/avant_probe
./build/debug/avant_probe --json | python3 -m json.tool
./build/debug/avant_probe --capabilities
```

## Manual configure

If you prefer not to use presets:

```bash
cmake -S . -B build -G "Unix Makefiles" \
  -DCMAKE_BUILD_TYPE=Release \
  -DAVANT_WARNINGS_AS_ERRORS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Options

| Option | Default | Effect |
| --- | --- | --- |
| `AVANT_BUILD_TESTS` | `ON` | Build the test suite |
| `AVANT_BUILD_EXAMPLES` | `ON` | Build examples |
| `AVANT_WARNINGS_AS_ERRORS` | `OFF` | Add `-Werror` |
| `AVANT_SANITIZE` | `none` | `address` (ASan+UBSan) or `thread` (TSan) |

## Targets

| Target | Type | Contents |
| --- | --- | --- |
| `avant_core` | library | version, errors, capability ledger, device value types, report |
| `avant_compute` | library | device catalog validation, host probe |
| `avant_backends` | library | CUDA/HIP/Vulkan discovery through `dlopen` |
| `avant_runtime` | library | session lifecycle |
| `avant_probe` | executable | inventory CLI |
| `avant_example_host_report` | executable | minimal public-API example |
| `avant_*_tests` | executables | unit tests, one CTest case per behaviour |

## Formatting

```bash
clang-format --dry-run --Werror $(find core compute backends runtime tools examples tests include -name '*.cpp' -o -name '*.hpp')
clang-format -i <file>
```

CI runs the check with `clang-format` from the distribution; the config is
`.clang-format` at the repository root.

## Platform notes

- **Linux:** full host discovery. `/proc/cpuinfo`, `/proc/meminfo` and
  `/sys/devices/system/node` are used; missing files produce `partial`
  discovery with a note, not fabricated values.
- **Containers:** CPU and memory numbers reflect the container's view. On a
  host with cgroup limits, logical cores may be smaller than the physical
  machine; the report states what it observed, not what the machine could have.
- **macOS / Windows:** the project compiles, but host discovery is limited to
  logical core count and reports `partial`. Driver probing is POSIX-only today
  and returns `not_supported` elsewhere.

## Troubleshooting

| Symptom | Cause | Fix |
| --- | --- | --- |
| `CMake 3.28 or higher is required` | Older CMake | Install a newer CMake or use the `pip install cmake` wheel |
| `Ninja` not found with presets | Preset pins the Ninja generator | Install Ninja or use the manual configure command above |
| `std::expected` not found | Compiler too old | Use GCC 13+ or Clang 17+ |
| `avant_probe` reports `partial` host discovery | `/proc` or `/sys` unavailable (container, non-Linux) | Expected; the report names what was missing |
| Tests fail only in CI | Different toolchain | Reproduce with the same compiler and `-DAVANT_WARNINGS_AS_ERRORS=ON` |
