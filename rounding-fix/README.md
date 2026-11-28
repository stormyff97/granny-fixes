# Granny 2.9: wrong rounding of negative numbers in 64-bit builds

## Where

`granny_conversions.h`, the `Round*` helpers. Each one has two implementations:
- **x86 (32-bit):** `fld` + `fistp`, i.e. round to nearest, ties to even;
- **every other processor (`#else`), including x64 and ARM64:** `int32(Float + 0.5f)` and the like.

`PROCESSOR_X86` is set only for `_M_IX86` / `__i686`, so x64 and ARM64 builds always use the `#else` path.

| Function | `#else` path in 2.9.12 |
|---|---|
| `RoundReal32ToInt32` | `int32(Float + 0.5f)` |
| `RoundReal64ToInt32` | `int32(Float + 0.5f)` |
| `RoundReal64ToUInt32` | `uint32(Float + 0.5f)` |
| `RoundReal64ToUInt64` | `uint64(Float + 0.5f)` |
| `RoundReal64ToInt64` | `int64(Float + 0.5f)` |

## Why it is a bug, not a design choice

A C/C++ float-to-int conversion truncates toward zero. `int(x + 0.5)` therefore rounds correctly only for `x >= 0`. For negative values it rounds one step toward zero:
- `-4.6 + 0.5 = -4.1 → -4`, while the correct result (and the x86 result) is `-5`;
- `-1.5 → -1`, while x86 gives `-2`.

The x86 path of the same function rounds to nearest, so the same Granny call gives different results on 32-bit and 64-bit builds. The unsigned variants have no negative values, but they still differ from x86 on exact halves (`2.5`: x86 gives `2`, the `#else` path gives `3`).

## Where it matters

`granny_data_type_conversion.cpp`, `Normalize()`, i.e. `RoundReal32ToInt32(Value * Maximum)`, runs every time Granny **writes a normalized member from a float**: `BinormalInt8/16` (compressed normals, tangents, binormals) and `NormalUInt8/16` (weights, colors). This covers `GrannyConvertVertexLayouts`, `GrannyConvertSingleObject`, file writing, and any layout conversion to compressed formats.

Round trip `BinormalInt16 → Real32 → BinormalInt16`, 64-bit build:

| Original | After reading (float) | Rewritten, 2.9.12 x64 | Rewritten, fixed |
|---|---|---|---|
| -5 | -0.000152592547 | **-4** | -5 |
| -1 | -3.05185094e-05 | **0** | -1 |
| -32767 | -1.0 | **-32766** | -32767 |
| -1000 | -0.0305185094 | **-999** | -1000 |
| 5 | 0.000152592547 | 5 | 5 |

The table above was measured with `GrannyConvertVertexLayouts` on Granny 2.9.12 built from source for 64-bit. Reproducing `Normalize` over the whole range, **all 32,767 negative `BinormalInt16` values** and **all 127 negative `BinormalInt8` values** come back one step closer to zero. With the fix, none do. A model read and rewritten several times drifts a little more at every pass.

Other users of `Round*`:
- the `Real32` / `Real16` → integer member conversion;
- curve (animation) compression knots and controls;
- `granny_control.cpp` and `granny_image_operations.cpp`. These use positive values, so they are only affected on exact halves.

Not affected:
- reading compressed values, which is a division;
- data stored as `Real32`;
- 32-bit builds.

## Fix

Use `lrintf` / `lrint` / `llrint`. With the default FPU mode they round to nearest, ties to even, exactly like `fistp`, so a 64-bit build gives the same results as the 32-bit one. [`granny_conversions.patch`](granny_conversions.patch) contains only the changed lines, against Granny **2.9.12**:

```sh
cd <granny>/source
patch -p1 < granny_conversions.patch
```

By hand:
1. add `#include <math.h>` at the top of `granny_conversions.h`, before `#include "header_preamble.h"`;
2. replace the five `#else` returns listed above.

`granny_conversions.h` is included almost everywhere, so **rebuild the whole Granny library**.

Notes:
- `lrint*` follow the current FPU rounding mode, as `fistp` does on x86. Programs that never change it (`_controlfp`, `fesetround`) get round-to-nearest-even.
- MSVC provides `lrint`/`llrint` since Visual Studio 2013.

## Verification

- [`examples/rounding_test.cpp`](../examples/rounding_test.cpp) runs the round trip with `GrannyConvertVertexLayouts`.
  - Before the fix (64-bit build): `-5 -> -4 WRONG`, `-1 -> 0 WRONG`, and so on.
  - After the fix: every line `OK`.
- Rewriting a set of existing `.gr2` files with the fixed library: files without negative compressed values to rewrite stay **byte-identical**. In our test corpus, 71 rewritten files were identical.

## Not verified yet

- **Official 64-bit DLLs** (2.9.x, 2.11, 2.12): they are built from the same source and should behave the same way, but this has **not been tested directly**. The bug was verified only on libraries built from the 2.9.12 source. Running [`examples/rounding_test.cpp`](../examples/rounding_test.cpp) against an official x64 DLL settles it: `WRONG` lines mean the DLL has the bug.
- **Later versions:** we do not know whether RAD fixed this after 2.9.12.

## Related: `FloorReal32ToInt32` / `CeilingReal32ToInt32`

Their `#else` paths are wrong on exact integers (`Floor(-2.0) = -3`, `Ceiling(2.0) = 3`, `Ceiling(0.0) = 1`). They are used by image scaling and by `VariableDeltaAccumulation` root motion. An earlier version of this README wrongly said they were harmless. The fix is in [`../floor-ceiling-fix`](../floor-ceiling-fix/).
