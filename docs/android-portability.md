# Android portability of the AvanT native library

**Status:** feasibility evidence, 2026-12-11. Android is **not a supported
platform**. The arm64-v8a C ABI library cross-builds, but it has not been loaded
or executed on an Android device or emulator.

This document records what was actually built and checked. It does not claim
runtime support, performance, or guest execution.

## 1. Test environment

| Item | Value |
| --- | --- |
| Host | Debian GNU/Linux 13 (trixie), x86_64 |
| Kernel | Linux 6.8.0 |
| `/dev/kvm` | absent |
| Host QEMU | `qemu-system-x86_64` 10.0.13, `qemu-img` |
| Android SDK / emulator | not installed |
| Android device / ARM64 host | not available |
| Android NDK | r28c, downloaded and used from `/tmp` |

The host has no Android runtime, so the Android linker, SELinux domain,
package manager, and app sandbox were not exercised.

## 2. Cross-build result

The C ABI shared library was configured with the NDK CMake toolchain:

```bash
export ANDROID_NDK_HOME=/path/to/android-ndk-r28c
cmake --preset android-arm64
cmake --build --preset android-arm64
```

The `android-arm64` preset uses:

```text
ANDROID_ABI=arm64-v8a
ANDROID_PLATFORM=android-29
ANDROID_STL=c++_shared
AVANT_BUILD_TESTS=OFF
AVANT_BUILD_PYTHON=OFF
AVANT_BUILD_CAPI=ON
```

The build completed and produced `build/android-arm64/libavant.so`.

ELF inspection with the NDK `llvm-readelf` reported:

```text
ELF64, little endian, AArch64, DYN (shared object)
SONAME: libavant.so
NEEDED: libm.so
NEEDED: libc++_shared.so
NEEDED: libdl.so
NEEDED: libc.so
LOAD: R E, align 0x4000
LOAD: RW,  align 0x4000
```

The `0x4000` segment alignment is the 16 KB alignment required for Android 15+
16 KB-page devices. NDK r28 produces this alignment by default.

The repository's `tests/android/abi_probe.c` fixture was also cross-built:

```bash
aarch64-linux-android29-clang \
  -Iinclude -Lbuild/android-arm64 \
  -o /tmp/android_abi_probe tests/android/abi_probe.c -lavant
```

It is an AArch64 PIE with interpreter `/system/bin/linker64` and
`NEEDED: libavant.so`, `libdl.so`, `libc.so`. It was **not executed** because
there was no Android linker or Android device.

## 3. Packaging requirements

An Android host application must treat AvanT as a normal APK native library:

- package `libavant.so` under `lib/arm64-v8a/`;
- package `libc++_shared.so` from the same NDK because `libavant.so` has a
  `DT_NEEDED` entry for it;
- load it with `System.loadLibrary("avant")` or `dlopen("libavant.so")` from
  the app native library namespace;
- keep native libraries uncompressed and 16 KB-aligned for Android 15+ devices;
- do not expect `LD_LIBRARY_PATH`, arbitrary filesystem search paths, or
  loading non-public system libraries to work.

Android's linker namespaces allow an app to load its own native libraries and
public NDK libraries. The AvanT library does not require a private platform
library, so the namespace boundary is not itself a blocker.

The C ABI is process-local. Opaque handles remain valid only in the process that
created them. The existing C ABI rules for ownership, destruction and exception
mapping still apply.

## 4. What is not verified

- Loading `libavant.so` on a real Android device.
- Calling `avant_capi_abi_version()` or any AHNR operation from an Android app.
- Reading `/proc/meminfo`, `/sys/class/drm`, `/sys/bus/pci` and cgroup files
  under the `untrusted_app` SELinux domain. Discovery is written to degrade to
  unavailable/unknown values when a file cannot be read, but that path has not
  been tested on Android.
- Android app memory limits. The current host-memory discovery reports host
  capacity and cgroup limits; an Android app's process memory class may be a
  tighter limit that is not represented by those files.
- Thread creation, CPU affinity, and `sched_getaffinity` behaviour inside an
  Android app process.
- 16 KB-page execution, as opposed to 16 KB ELF alignment.
- Any performance claim. No benchmark was run on Android.

## 5. Changes made for this feasibility work

- Added the `android-arm64` CMake configure/build preset. It is a cross-build
  preset only; it does not add Android to the supported-platform list.
- Capability, GPU and fabric reports now emit `os: "android"` when compiled with
  the Android toolchain instead of reporting every Android host as `linux`.
  This is a reporting correction, not a support claim.

## 6. Next step

The smallest honest next step is an Android host fixture that:

1. packages `libavant.so` and `libc++_shared.so` in an APK;
2. loads the library and calls `avant_capi_abi_version()`;
3. prints the ABI version and the capability report to logcat;
4. is run on a real arm64 Android device, with the device model, Android
   version, page size, and SELinux mode recorded.

That fixture would move the classification from "cross-build verified" to
"loaded and executed on Android". It would still not establish guest execution
or performance.
