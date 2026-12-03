# Granny 2.9: `CompressCurve` returns curves out of tolerance and says they are within

Affects tools that **compress animation curves** with Granny 2.9: your own exporter or converter, the preprocessor's `RecompressAnims`, anything that calls `GrannyCompressCurve` or `GrannyFitBSplineToSamples`. The runtime (sampling curves that are already written) is not affected.

## Where

- `granny_bspline_solver.cpp`, `FitBSplineToSamples`;
- `granny_compress_curve.cpp`, `CompressCurve`.

## What goes wrong

1. **The measured curve is not the returned curve.** `FitBSplineToSamples` searches knots in *sample-index time* (knots from `0` to `SampleCount - 1`). It measures the error on a curve built in the requested format, quantization included, and adds knots until every sample is within tolerance. After the loop it **rebuilds** the curve in seconds: it multiplies the knots by `dT`, builds a new curve and returns that one, without measuring it.
   - Formats with quantized knots (`K8u`, `K16u`) store the knot scale truncated to its top 16 bits (`OneOverKnotScaleTrunc`). The truncation of `255 / (SampleCount - 1)` and of `255 / ((SampleCount - 1) * dT)` is different, so after the rebuild the knots land on a different grid and can move by up to one grid step (`KnotMax / 255` with 8-bit knots).
   - Samples next to a moved knot are then evaluated on another span of the spline. `*AchievedTolerance` still says `true`.
2. **Sample 0 is never measured.** `GetSquaredErrorOverCurve` starts from sample 1 (the source even says `// QUERY: Why does this start from sample 1 and not sample 0?`), and so does `AddKnotIfAboveError`.
3. **Minor: the flag returned by `CompressCurve` belongs to the float curve.** `CompressCurve` builds a `DaK32fC32f` curve first, keeps its flag, then may replace the curve with a smaller format, and at the end returns the flag of the `DaK32fC32f` curve.
   - A quantized curve replaces the result only if its own flag is `true`, so this never turns a missed tolerance into `true` by itself: the false `true` comes from point 1.
   - It can however return `false` for a quantized curve that met the tolerance, when the float curve missed it.

## Fix

[`granny_compresscurve.patch`](granny_compresscurve.patch), against Granny 2.9.12, only the changed lines:
- **`FitBSplineToSamples`:** after the rebuild in seconds, measure the returned curve at the real sample times with the solver's own metric and threshold (`GetSquaredErrorOverCurve` plus sample 0 through `GetSquaredError`, compared with `Square(ErrorThreshold)`). If it misses the tolerance, set `*AchievedTolerance = false` and `*CurveSizeInBytes = -1`, like the other "missed tolerance" exits of the function.
- **`CompressCurve`:** return the flag of the curve that is actually returned. With `AllowReductionOnMissedTolerance` a reduced curve is still accepted as before, and the flag says `false`, as before.

What changes and what does not:
- **The curves that are built do not change.** Only which one is accepted changes: a quantized format that misses the tolerance after the rebuild is no longer chosen, and `CompressCurve` goes on with the next format (often `K16u`, or the float curve). Some curves get bigger.
- The files written are ordinary Granny 2.9 files.
- Cost: one more evaluation per sample for each format tried.

```sh
cd <granny>/source
patch -p1 < granny_compresscurve.patch
```

Then rebuild the library.

## Verification

[`examples/compresscurve_tolerance_test.cpp`](../examples/compresscurve_tolerance_test.cpp) compresses 4000 smooth random curves with `DaK8uC8u` only and the exporter's solver flags (`ExtraDOFKnotZero | ForceEndpointAlignment`): dimension 3 at tolerance 0.01 and dimension 9 at 0.001. Every curve returned with the flag `true` is evaluated with `GrannyEvaluateCurveAtT` at `k * dT`. Granny 2.9.12 built from source, 64-bit Linux (GCC `-O1`):

| | Original | Fixed |
|---|---|---|
| `DaK8uC8u` curves declared within tolerance | 1650 | 794 |
| of which out of tolerance at the sample times | **850** (worst: error 0.116 at tolerance 0.01) | **0** |
| `DaK32fC32f` curves declared within tolerance, out of it (check of the measurement) | 1062, 1 | 1917, 0 |

The float curves show that the measurement agrees with the solver's: they are within tolerance except one, which the fix also catches.

The original analysis also measured 437 curves of real files, recompressed with the exporter's format lists and default tolerances: 30 were out of tolerance with the flag `true` (all with 8-bit knots, usually by one or two quantization steps); 6 remained after the fix, for reasons unrelated to this defect (animation duration not a multiple of the time step, resolution of the quaternion metric near 0.1°).

## Without changing Granny

Measure every curve returned by `CompressCurve` yourself, as the runtime samples it (at `k * TimeStep`, sample 0 included). If it is out of tolerance, compress it again without that format, down to `DaK32fC32f`.

## Not verified yet

- The official DLLs (2.9.12, 2.11) have not been run through the test.
- The test only uses `DaK8uC8u`. `K16u` formats have the same scale truncation with a 256 times finer grid.
