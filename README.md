# granny-fixes

Fixes for people who still build on the **Granny 2.9** runtime (RAD Game Tools):

| Folder | What it is |
|---|---|
| [`bitknit2/`](bitknit2/) | A standalone **BitKnit2 decoder** that lets Granny 2.9 read `.gr2` files written by the 2.11 / 2.12 exporters. |
| [`conversion-fix/`](conversion-fix/) | A fix for a **pointer-conversion bug** in Granny 2.9 that corrupts memory when a 64-bit program loads certain 32-bit `.gr2` files. |
| [`rounding-fix/`](rounding-fix/) | A fix for the **rounding of negative numbers** in 64-bit builds (x64, ARM64): compressed normals drift toward zero at every write. |
| [`floor-ceiling-fix/`](floor-ceiling-fix/) | A fix for **`Floor` / `Ceiling` on exact integers** in 64-bit builds: black pixels in box-filtered image scaling, wrong root motion at loop boundaries. |
| [`compresscurve-tolerance-fix/`](compresscurve-tolerance-fix/) | A fix for **`CompressCurve`** returning quantized curves out of tolerance with `CurveAcheivedTolerance = true`. |
| [`endtrackgroup-uninitialized-fix/`](endtrackgroup-uninitialized-fix/) | A fix for **`EndTrackGroup`** leaving `InitialPlacement` and `LoopTranslation` uninitialized. |
| [`beginfileinmemory-uninitialized-fix/`](beginfileinmemory-uninitialized-fix/) | A fix for **`BeginFileInMemory`** leaving `StringDatabaseCRC` uninitialized in the file header. |
| [`dak32fc32f-identity-padding-fix/`](dak32fc32f-identity-padding-fix/) | Fixes for **`DaK32fC32f` curves**: uninitialized `Padding` in curves loaded from 2.4 files, and an integer division by zero with the identity curve in the track group builder. |
| [`android-linux-port/`](android-linux-port/) | Everything needed to **build Granny 2.9.12 from source** for **Android arm64-v8a**, **Linux x86-64** and **Win64**: patches, a POSIX platform layer, CMake and build scripts. |
| [`localposefromworldpose-firstbone-fix/`](localposefromworldpose-firstbone-fix/) | A fix for **`LocalPoseFromWorldPose`** and **`LocalPoseFromWorldPoseNoScale`** overwriting bones `0 .. FirstBone - 1` when called with `FirstBone > 0`. |

> **This repository contains no Granny source code, headers or binaries.**
> You need your own licensed copy of Granny. Granny is a product of RAD Game Tools (now Epic Games).

---

## 1. BitKnit2 decoder

### The problem

Granny 2.11 introduced a new section compression, **BitKnit2** (section format `4`). Granny 2.9 only knows formats `0`–`2` (none, Oodle0, Oodle1): `GrannyReadEntireFile*` fails with `Unrecognized compression type 4` and returns `NULL`.

Everything else in a 2.11/2.12 file (header, section table, pointer and marshalling fixups, CRC, type tree, curve formats) is readable by Granny 2.9. BitKnit2 is the only blocking difference.

### How BitKnit2 is stored in a `.gr2`

- **Section data:** `DataSize` compressed bytes at `DataOffset`. One single stream starting with the 16-bit magic `0x75B1`, expanding to exactly `ExpandedDataSize` bytes.
  - `First16Bit` / `First8Bit` still refer to the expanded data, but they do **not** split the compressed stream as they do with Oodle.
  - This is why Granny 2.11's own `GrannyDecompressData` (three sub-streams) rejects format 4, while `GrannyDecompressDataChunk` accepts it.
- **Fixup tables are compressed too.** At `PointerFixupArrayOffset` / `MixedMarshallingFixupArrayOffset` there is a `uint32` with the compressed length, followed by a BitKnit2 stream that expands to `Count × 12` (pointer fixups) or `Count × 16` (marshalling fixups) bytes.
  - An empty table (`Count == 0`) may have an offset past the end of the file: ignore it.
- **Compression flags:** `GrannyGetCompressionTypeFlags(4)` in Granny 2.11 returns `7`, i.e. fixup compression + sub-section merging + incremental decompression.

### What the decoder does

`granny_bitknit2_expand_file()` takes a whole `.gr2` in memory and, if it has BitKnit2 sections, writes an **equivalent file without BitKnit2**:
- BitKnit2 sections are stored uncompressed (format 0);
- fixup tables are decompressed;
- data is realigned to 4 bytes;
- `TotalSize` and the CRC are recomputed.

Granny 2.9 then reads that file with its own, unmodified code. Files without BitKnit2 are left untouched.

```cpp
#include "granny.h"
#include "granny_bitknit2.h"

granny_file* ReadGr2(const void* data, size_t size)
{
    std::vector<uint8_t> expanded;
    GrannyBitknit2Expansion info;
    std::string error;
    if (!granny_bitknit2_expand_file(static_cast<const uint8_t*>(data), size, expanded, info, error))
        return nullptr;                                   // error explains why (e.g. BitKnit1)
    if (info.expanded)
        return GrannyReadEntireFileFromMemory((granny_int32x)expanded.size(), expanded.data());
    return GrannyReadEntireFileFromMemory((granny_int32x)size, data);
}
```

`GrannyReadEntireFileFromMemory` copies everything during the call, so the expanded buffer can be freed right after. See [`examples/read_with_granny.cpp`](examples/read_with_granny.cpp).

Properties:
- C++14, no dependencies, no exceptions, every read bounds-checked;
- `-Wall -Wextra -Wshadow-all -Wconversion` clean;
- unity-build safe (named namespace, no file-level `using`).

### Verification

Checked against the official Granny **2.11.8.0** DLL:
- the decoder output is **byte-identical** to `GrannyBitKnitDecompress` and to `GrannyDecompressDataChunk` on 34 sections and 51 fixup tables (1,504,228 bytes);
- the data tree read by the 2.11 DLL from the original file is identical to the one read by Granny 2.9.12 from the expanded file (17/17 files).

### Limits

- **BitKnit1** (format 3, Granny 2.10) is not supported: the function returns an explicit error. It was never seen in the files we tested.
- Only little-endian files are expanded. Others are passed through unchanged, and Granny reports its own error.
- **Writing:** Granny 2.9 cannot compress BitKnit2. A file rewritten by Granny 2.9 uses another compression (for example Oodle1).

### Credits

The rANS/BitKnit2 decoder is derived from **pybg3** by Mackenzie Straight (MIT).

Format references:
- [`libbg3/docs/bitknit2.txt`](https://github.com/eiz/libbg3/blob/main/docs/bitknit2.txt);
- Fabian Giesen, *"A very brief BitKnit retrospective"* and *"Repeated match offsets in BitKnit"*.

---

## 2. Pointer-conversion fix (32-bit files in 64-bit programs)

When a 64-bit program loads a 32-bit `.gr2`, Granny converts it at load time (`Converting pointer size from 32 to 64`). If the file contains a variant with a **type but no data** (an empty variant array, or a variant with a null object), the conversion emits one pointer fixup too few. A stale, untranslated fixup then gets applied somewhere in the converted data: crashes, or silently corrupted data.

Details, how to apply the fix, and verification: [`conversion-fix/README.md`](conversion-fix/README.md).

---

## 3. Rounding fix (64-bit builds)

On every non-x86 processor, Granny's `Round*` helpers use `int(x + 0.5)`, which truncates negative values toward zero (`-4.6 → -4`). The x86 path rounds to nearest. As a result, a 64-bit build that writes or converts normalized data (`BinormalInt8/16`, `NormalUInt8/16`) shifts every negative value one step toward zero at each write. The fix uses `lrint`/`llrint`, which give the same results as the x86 path.

Details, patch and test: [`rounding-fix/README.md`](rounding-fix/README.md), [`examples/rounding_test.cpp`](examples/rounding_test.cpp).

---

## 4. Floor / Ceiling fix (64-bit builds)

On every non-x86 processor, `FloorReal32ToInt32` subtracts 1 from every negative value and `CeilingReal32ToInt32` adds 1 to every non-negative value, exact integers included (`Floor(-2.0) = -3`, `Ceiling(2.0) = 3`). The effects are:
- `GrannyScaleImage` with the box filter produces black pixels in magnification;
- `VariableDeltaAccumulation` root motion picks the wrong loop when the interval starts exactly on a loop boundary.

The fix uses `floorf`/`ceilf` with `fistp`'s out-of-range value, and matches x87 `fistp` on all 2³² floats.

Details, patch and test: [`floor-ceiling-fix/README.md`](floor-ceiling-fix/README.md), [`examples/floor_ceiling_test.cpp`](examples/floor_ceiling_test.cpp).

---

## 5. CompressCurve tolerance fix (curve compression)

`FitBSplineToSamples` measures the error on one curve, then rebuilds the curve with knots scaled by `dT` and returns the rebuilt one without measuring it. With quantized knots (`K8u`, `K16u`) the rebuilt knots can move by a grid step, so `GrannyCompressCurve` can return a curve that misses the tolerance with `CurveAcheivedTolerance = true`. The fix measures the returned curve (sample 0 included) and returns the flag of the curve actually chosen. Only tools that compress curves are affected, not the runtime.

Details, patch and test: [`compresscurve-tolerance-fix/README.md`](compresscurve-tolerance-fix/README.md), [`examples/compresscurve_tolerance_test.cpp`](examples/compresscurve_tolerance_test.cpp).

---

## 6. Uninitialized fields and a division by zero in the builders

Programs that build or write Granny data (exporters, converters, editors) can hit three omissions and one crash:
- `GrannyEndTrackGroup` leaves `InitialPlacement` and `LoopTranslation` uninitialized ([`endtrackgroup-uninitialized-fix/`](endtrackgroup-uninitialized-fix/));
- `GrannyBeginFileInMemory` leaves `StringDatabaseCRC` uninitialized, and it ends up in the file header ([`beginfileinmemory-uninitialized-fix/`](beginfileinmemory-uninitialized-fix/));
- `CurveMakeStaticDaK32fC32f` does not write `Padding`, so curves loaded from Granny 2.4 files carry random bytes ([`dak32fc32f-identity-padding-fix/`](dak32fc32f-identity-padding-fix/));
- a `DaK32fC32f` identity curve given to the track group builder causes an integer division by zero ([`dak32fc32f-identity-padding-fix/`](dak32fc32f-identity-padding-fix/)).

Each is a one- or two-line fix. Test: [`examples/file_builder_curve_test.cpp`](examples/file_builder_curve_test.cpp).

---

## 7. Android arm64, Linux x86-64 and Win64 builds

Granny 2.9 supports Android only as 32-bit ARM and its source package has no Android/Linux platform layer. [`android-linux-port/`](android-linux-port/) adds:
- `granny_arm64.patch`: AArch64 detection, 64-bit pointers, and the 4-byte structure packing that the library's internal headers otherwise apply only on x86-64 (without it, library and public header disagree on structure layouts);
- `granny_msvc.patch`: two changes for recent MSVC and Windows SDKs;
- a POSIX platform layer (file reader, clock, thread yield, atomics) for Android and Linux;
- one `CMakeLists.txt` and build scripts for Win64, Android (Windows or Linux/macOS host) and Linux.

The Linux build is also the quickest way to run the programs in [`examples/`](examples/).

Details: [`android-linux-port/README.md`](android-linux-port/README.md).

---

## 8. LocalPoseFromWorldPose with FirstBone > 0 (pose range)

`GrannyLocalPoseFromWorldPose` and `GrannyLocalPoseFromWorldPoseNoScale` take a bone range `[FirstBone, FirstBone + BoneCount)`, but their loop runs down to bone 0 instead of stopping at `FirstBone`. With `FirstBone > 0`, the local transforms of bones `0 .. FirstBone - 1` are recomputed from the world pose and overwritten. The requested bones are correct and nothing is written out of bounds; calls with `FirstBone = 0` are not affected. The fix stops both loops at `FirstBone`, and full calls give the same bytes as before.

Details, patch and test: [`localposefromworldpose-firstbone-fix/README.md`](localposefromworldpose-firstbone-fix/README.md), [`examples/local_pose_first_bone_test.cpp`](examples/local_pose_first_bone_test.cpp).

---

## License

MIT, see [`LICENSE`](LICENSE). The pybg3 notice is kept in `bitknit2/granny_bitknit2.cpp`.
