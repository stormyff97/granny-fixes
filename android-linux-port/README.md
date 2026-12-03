# Granny 2.9.12 for Android arm64, Linux x86-64 and Win64

Everything needed to build the **Granny 2.9.12** runtime from source as a static library for:

| Platform | Compiler | Library |
|---|---|---|
| Android arm64-v8a | Android NDK (clang) | `libgranny2_static_arm64.a` |
| Linux x86-64 | GCC or clang | `libgranny2_static_linux_x64.a` |
| Win64 | MSVC x64 | `granny2_static_x64.lib` |

Granny 2.9 supports Android only as 32-bit ARM and has no Android/Linux platform layer in the source package (only `winxx`, `ps3`, `wii`, `wiiu`, `xenon`). This folder adds what is missing. It contains no Granny code: you need your own licensed copy of the SDK sources.

## Contents

| Path | What it is |
|---|---|
| [`granny_arm64.patch`](granny_arm64.patch) | Changes to 8 SDK files for AArch64 (Android arm64-v8a). |
| [`granny_msvc.patch`](granny_msvc.patch) | Two changes for recent MSVC and Windows SDKs. |
| [`posix/`](posix/) | New platform layer for Android and Linux: file reader, clock, thread yield, atomics. |
| [`win64/win64_rrAtomics_msvc.cpp`](win64/win64_rrAtomics_msvc.cpp) | Optional Win64 atomics, compiler intrinsics only. |
| [`build/`](build/) | `CMakeLists.txt` and build scripts for the three platforms. |

## What the patches change

### `granny_arm64.patch` (needed for Android)

- **Processor and pointer size.** `granny_processor.h` knows Android only as 32-bit ARM (`ANDROID_ARM`), `rrCore.h` hard-codes Android to 32 bit and defines 64-bit integer types (`RAD_UINTa`, `RAD_SINTa`) only for x64, and the public `granny.h` falls back to `GRANNY_32BIT_PTR`. The patch adds AArch64 to all three:
  - `granny_processor.h`: ARM, little endian, 64-bit pointers, detected from `__aarch64__` or from an explicit `ANDROID_ARM64` define (the convention of Granny 2.11);
  - `rrCore.h`: `__RAD64__` and 64-bit `RAD_UINTa`/`RAD_SINTa`;
  - `winxx/win64/granny.h`: `GRANNY_64BIT_PTR`.
- **Structure packing: the trap.** The public `granny.h` packs every structure to 4 bytes on Linux/Android. The library's internal headers (`header_preamble.h`, `header_postfix.h`, `granny_cpp_settings.h`) do it only with MSVC or on x86-64. On AArch64 the library and its users would see **different layouts** for the same structures: a `struct { int32; void* }` is 16 bytes inside the library and 12 outside. Everything compiles and links, then crashes or reads wrong data. The patch adds `__aarch64__` to the three conditions.
- **Containers.** `contain.inl` uses a 64-bit `CONTAINER_INTPTR` only on x86-64; the patch adds AArch64.
- **Platform detection.** `granny_platform.h` and `rrCore.h` test `ANDROID`; the NDK's clang defines `__ANDROID__`. The patch accepts both.

Linux x86-64 needs no patch: Granny 2.9 already handles it, it only lacks the platform layer. `granny_arm64.patch` changes nothing there.

### `granny_msvc.patch` (Win64 with recent toolchains)

- `winxx/winxx_granny_windows.h`: `header_preamble.h` sets `#pragma pack(4)`, and `<windows.h>` is included under it. Recent Windows SDKs check the packing with a `static_assert` in `winnt.h`. The patch restores the default packing around that include only, instead of defining `WINDOWS_IGNORE_PACKING_MISMATCH`, which only hides the mismatch.
- `winxx/winxx_granny_windows.cpp`: an explicit `LPVOID` cast for a string literal, which conforming compilers (`/permissive-`, `/Zc:strictStrings`) reject.

### Applying them

```sh
cd <granny>/source
patch -p1 < granny_arm64.patch
patch -p1 < granny_msvc.patch
```

Like the other patches of this repository they contain only the changed lines, against Granny 2.9.12. They are independent of the other fixes and can be applied in any order with them.

## The platform layer

On Android and Linux the library is built from the SDK's common sources plus:
- **new, in [`posix/`](posix/)** (POSIX and libc only):
  - `posix_granny_file_reader.cpp`: file reader on `stdio`;
  - `posix_granny_system_clock.cpp`: `clock_gettime(CLOCK_MONOTONIC)`;
  - `posix_granny_threads.cpp`: `sched_yield`;
  - `posix_rrAtomics.cpp`: RAD atomics on the clang/gcc `__atomic` builtins;
- **already in the SDK** (portable ANSI implementations):
  - from `wiiu/`: `ansi_granny_assert`, `ansi_granny_file_operations`, `ansi_granny_file_writer`, `ansi_granny_memory`, `ansi_granny_std`;
  - from `winxx/win64/`: `ansi_granny_accelerated_deformers`, `ansi_granny_bone_operations`, `ansi_granny_matrix_operations`, and `granny.cpp` (the public `Granny*` API, the same on every platform).

On Win64 the SDK's own `winxx/` and `winxx/win64/` sources are used. Atomics come from RAD's `winxx/win32_rrAtomics.cpp`, plus `win64_rrAtomics_x64.asm` if your package has it. With `-DGRANNY_INTRINSIC_ATOMICS=ON` the build uses [`win64/win64_rrAtomics_msvc.cpp`](win64/win64_rrAtomics_msvc.cpp) instead (intrinsics only).

## Building

The scripts in [`build/`](build/) take the SDK's `source` folder (the one with `granny_file.cpp`) and an optional output folder. The SDK must contain the `.inl` files (`granny_contain.inl`, `contain.inl`, `sort.inl`, `granny_generic_deformer_wrapper.inl`, `granny_generic_deformers.inl`) and the shared RAD `.c` sources (`arithbit.c`, `radlz.c`, `binktc.c`, ...): some source packages ship only `.cpp` and `.h`, and the CMake stops with an explicit message if something is missing.

| Platform | Command | Needs |
|---|---|---|
| Win64 | `build_win64.bat <granny>\source [out]` | "x64 Native Tools Command Prompt", cmake, ninja |
| Android, Windows host | `build_android.bat <granny>\source [out]` | cmake, ninja, `NDKROOT` |
| Android, Linux/macOS host | `./build_android.sh <granny>/source [out]` | cmake, `ANDROID_NDK_ROOT` or `NDKROOT` |
| Linux x86-64 | `./build_linux.sh <granny>/source [out]` | cmake, GCC or clang |

Without an output folder the library goes to `build/_build/<platform>/lib`. You can also call CMake directly:

```sh
cmake -S build -B <build dir> -DGRANNY_SOURCE_DIR=<granny>/source [-DGRANNY_OUTPUT_DIR=<out>]
```

Build settings: release, `-fPIC`, no RTTI and no exceptions (`/GR-` with MSVC), C++11 with extensions (the 2012 code uses `register`). Android: `android-26`, `c++_shared`. MSVC: `/MD` unless `CMAKE_MSVC_RUNTIME_LIBRARY` says otherwise.

> **Warning.** Some copies of the SDK sources ship their own `CMakeLists.txt` in `source/`. One of them implements `rrAtomicCAS32` with the signature of `InterlockedCompareExchange` instead of RAD's `(destination, pointer to expected value, new value) → bool`, which breaks the lock of Granny's allocator. This build lives in its own folder and does not use it.

## Using the library

- Define `BUILDING_GRANNY_STATIC=1` in your program, as when building the library.
- Use the **patched** public header `winxx/win64/granny.h` on every platform. On Android it switches to 64-bit pointers by itself when the compiler defines `__aarch64__` (the NDK's clang does); otherwise define `ANDROID_ARM64=1`.
- On Android, files inside the APK cannot be opened with `fopen`. Read them in memory with your engine's file API and call `GrannyReadEntireFileFromMemory`.

For example, in an Unreal Engine `Build.cs`:

```csharp
PublicDefinitions.Add("BUILDING_GRANNY_STATIC=1");
PublicSystemIncludePaths.Add(Path.Combine(GrannyDir, "source", "winxx", "win64"));
if (Target.Platform == UnrealTargetPlatform.Android)
{
    PublicDefinitions.Add("ANDROID_ARM64=1");
    PublicAdditionalLibraries.Add(Path.Combine(GrannyDir, "lib", "android", "arm64-v8a", "libgranny2_static_arm64.a"));
}
else if (Target.Platform == UnrealTargetPlatform.Win64)
{
    PublicAdditionalLibraries.Add(Path.Combine(GrannyDir, "lib", "win64", "granny2_static_x64.lib"));
}
```

## Verification

- **In production:** the same patches, platform layer and CMake logic build the Granny libraries of an Unreal Engine 5.8 client, on Win64 (MSVC) and on Android arm64-v8a (UE's NDK), running on Android phones since November 2026. The scripts here are a generalized version of that build (no project paths, source and output folders as parameters).
- **Structure layouts:** `static_assert` on `file_info`, `mesh`, `model`, `bone`, `data_type_definition` and `variant`: the same size in the library's internal headers and in the public header on AArch64, and the same as on x86-64.
- **Linux x86-64**, from pristine 2.9.12 sources with every patch of this repository, built with `build_linux.sh` (GCC): all programs in [`../examples`](../examples) pass, including reading a 32-bit `.gr2` (pointer conversion) and a native 64-bit one.
- **arm64:** the same sources cross-compiled for AArch64 with clang (as Android, with `__ANDROID__` defined, against musl): the same programs, run under qemu, pass.
- Earlier tests of the platform layer: writing and reading `.gr2` files (32-bit little endian and native 64-bit), pointer conversion, rest and world poses, the allocator from 8 threads.

## Limits

- **Android:** arm64-v8a only. Not tested: 32-bit ARM, x86-64 (emulator), NDKs other than the one of Unreal Engine 5.8.
- **Linux:** x86-64 only. Linux arm64 needs more processor detection than `granny_arm64.patch` provides (its AArch64 branches are tied to Android).
- **Threads:** outside Windows, Granny 2.9 is built with `PLATFORM_SUPPORTS_MULTITHREADING 0`, so it has no internal locking beyond the allocator's. Call it from one thread at a time, or serialize the calls yourself.
- **Files inside an Android APK:** see "Using the library".
