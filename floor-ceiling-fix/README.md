# Granny 2.9: `Floor` / `Ceiling` wrong on exact integers in 64-bit builds

## Where

`granny_conversions.h`, `FloorReal32ToInt32` and `CeilingReal32ToInt32`. Like the `Round*` helpers (see [`../rounding-fix`](../rounding-fix/)), each has two implementations:
- **x86 (32-bit):** `X86RoundingOp`. It sets the rounding-control field of the x87 control word (toward −∞ / +∞), runs `fld` + `fistp`, then restores the control word. This is an exact floor/ceiling.
- **every other processor (`#else`), including x64 and ARM64:**
  ```cpp
  return((Float < 0.0f) ? (int32(Float) - 1) : int32(Float));   // Floor
  return((Float < 0.0f) ? int32(Float) : (int32(Float) + 1));   // Ceiling
  ```

## Why it is wrong

`int32(x)` truncates toward zero. The `- 1` / `+ 1` is meant to correct the truncation, but it is applied even when there is nothing to correct:

| Input | `Floor` (`#else`) | `Ceiling` (`#else`) |
|---|---|---|
| `2.5` | 2 ✔ | 3 ✔ |
| `-2.5` | −3 ✔ | −2 ✔ |
| **`-2.0`** (negative integer) | **−3** ✘ (should be −2) | −2 ✔ |
| **`0.0`**, **`-0.0`** | 0 ✔ | **1** ✘ (should be 0) |
| **`2.0`** (positive integer) | 2 ✔ | **3** ✘ (should be 2) |

Out of the `int32` range (and for NaN in `Ceiling`), the formula overflows, which is undefined behaviour in C++. `fistp` always returns the "integer indefinite" value `0x80000000` there.

## Where it matters (Granny 2.9.12 runtime)

| Code | Use | Affected |
|---|---|---|
| `granny_image_operations.cpp` | `#define ceil Ceiling` / `#define floor Floor` in `calc_contribs` (image scaling) | **yes** |
| `granny_controlled_animation.cpp`, `AccumulateControlledAnimationMotionVectors` | loop count of `VariableDeltaAccumulation` root motion | **yes** |
| `granny_spu_controlled_animation.cpp` | same code for SPU-format animations (also built for PC) | **yes** |
| `granny_curve.cpp`, `CurveFindKnot` (quantized curve formats) | `Floor(ScaledT)` with `ScaledT >= 0` (asserted) | no |
| `granny_string_formatting.cpp` | float digits, values `>= 0` | no |

**Image scaling** (`GrannyScaleImage`, texture builder MIP levels). When `center - width` is an exact integer, `Ceiling` returns the next integer, so the first contribution of the filter window is lost.
- **Box filter:** in magnification a pixel ends up with total weight 0, so its weights become NaN and the pixel comes out black. In minification, one source pixel is missing from the average.
  - 3 → 5 of `10 200 60` gives `10 0 200 0 60` instead of `10 10 200 200 60`.
  - 5 → 3 of `10 200 60 250 30` gives `105 60 30` instead of `105 130 140`.
- **Linear filter:** off-by-one-level differences.
- **Cubic filter** (the default): no difference, because the edge weight is exactly 0.

**Root motion with `VariableDeltaAccumulation`** (`GrannyGetRootMotionVectors`, and `GrannyUpdateModelMatrix`, which uses it). The start of the accumulation interval (`end − elapsed`) is negative when the interval crosses the loop start. When `StartLocalClock / LocalDuration` is an exact negative integer, `Floor` counts one loop too many. The motion returned is then the one from the other side of the loop boundary: up to tens of units of translation per loop on animations whose root moves or turns during the loop.

It happens when the interval starts exactly on a past loop boundary, i.e. `elapsed >= duration`. Typical cases are very short animations, skipped updates (a frame hitch longer than the animation) and time jumps. For generic elapsed times the results are bit-identical with and without the fix.

Not affected:
- reading and writing file data;
- curve sampling;
- 32-bit builds.

The official x64 DLLs (2.9.12, 2.11) contain the same formula at both places, according to their disassembly.

## Fix

```cpp
real32 const Floored = floorf(Float);            // ceilf for Ceiling
if (!(Floored >= -2147483648.0f && Floored < 2147483648.0f))
{
    return(int32(0x80000000u));                  // fistp "integer indefinite" (out of range, NaN)
}
return(int32(Floored));
```

- `floorf` / `ceilf` are exact (IEEE 754) and do not depend on the rounding mode, so they give the same integer as `fistp` with rounding toward −∞ / +∞.
- The range check returns explicitly what `fistp` stores out of range and for NaN, avoiding an undefined out-of-range conversion. Written as `!(a && b)`, it is also true for NaN.

[`granny_floor_ceiling.patch`](granny_floor_ceiling.patch) contains only the changed lines. It applies **after** [`../rounding-fix/granny_conversions.patch`](../rounding-fix/granny_conversions.patch), which already adds `#include <math.h>`:

```sh
cd <granny>/source
patch -p1 < granny_conversions.patch        # rounding-fix, if not applied yet
patch -p1 < granny_floor_ceiling.patch
```

Then rebuild the whole Granny library. `granny_conversions.h` is included everywhere, but in practice only `granny_curve`, `granny_controlled_animation`, `granny_spu_controlled_animation`, `granny_image_operations` and `granny_string_formatting` change.

## Verification

Run independently for this repository:
- **Exhaustive:** the fixed `FloorReal32ToInt32` and `CeilingReal32ToInt32` were compared with real x87 `fistp` (rounding control set toward −∞ / +∞) on **all 2³² `real32` bit patterns**: **0 differences**. The old `#else` formulas differ on tens of millions of in-range values each (every negative integer for `Floor`, every non-negative integer for `Ceiling`), and on every out-of-range value.
- **Build:** the patched header compiles with every file that uses the two functions.

From the original analysis (64-bit Linux build of the library), not re-run here:
- **Image scaling:** the two box-filter cases above, through `GrannyScaleImage`. [`examples/floor_ceiling_test.cpp`](../examples/floor_ceiling_test.cpp) reproduces them.
- **Root motion:** with the fix, the result at an elapsed time of exactly `k × duration` matches the result for the float just below it (same loop). Without the fix it matches the float just above it, i.e. the wrong loop. For generic elapsed times the two libraries are bit-identical.
- **Curves:** all non-constant curves of a test corpus are bit-identical with and without the fix.
- **Files:** 71 `.gr2` files rewritten with the fixed library are byte-identical, because file data does not go through `Floor` / `Ceiling`.
- **Objects:** only the five objects listed above change; the rest of the library is byte-identical.

## Not verified yet

- **Official 64-bit DLLs:** the formula is in their disassembly, but the test has not been run against them.
- **Granny 2.10 / 2.12:** no binaries checked.
