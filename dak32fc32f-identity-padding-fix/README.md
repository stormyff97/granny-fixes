# Granny 2.9: two defects of `DaK32fC32f` curves

Both are in `granny_curve.cpp`. [`granny_curve.patch`](granny_curve.patch), against Granny 2.9.12, fixes both with one line each.

## 1. `CurveMakeStaticDaK32fC32f` does not write `Padding`

- It writes `Format`, `Degree`, `KnotCount`, `Knots`, `ControlCount` and `Controls`, but not the `int16 Padding` member.
- Every other function that creates curves allocates cleared memory, so `Padding` is 0 in every curve Granny builds, except here.
- **Who calls it:** loading **Granny 2.4** files. Each `old_curve` of the file becomes a `DaK32fC32f` `curve2` through this function, in conversion memory that is not cleared (`GetSpace` in `granny_data_type_conversion.cpp`).
- **Effect:** random `Padding` in the curves of a loaded 2.4 file. The runtime never reads it, so sampling is correct. It matters to programs that save or compare the loaded tree, for example a 2.4 → 2.9 converter, which writes random bytes into the new file.
- **Fix:** `CurveData->Padding = 0;`.

## 2. Integer division by zero with the `DaK32fC32f` identity curve

- The dimension of a `DaK32fC32f` curve is computed as `ControlCount / KnotCount`.
- A `DaK32fC32f` with no knots and no controls is the identity curve: `CurveIsIdentity` says so, and `CompressCurve` returns it when the caller passes `DaK32fC32f` as `IdentityCompressionType` (the only choice for curves that must stay in the 2.4 `old_curve` layout, which only knows knots and controls).
- When the track group builder receives an identity curve (`GrannySetTransformTrackPositionCurve` and the others), `PushCurve` asks its dimension with `CurveGetDimensionUnchecked`: `0 / 0`, an **integer division by zero**. The program dies (`SIGFPE`, `EXCEPTION_INT_DIVIDE_BY_ZERO`).
- Granny itself guards this case elsewhere: `CurveGetDimension` returns 0 when there are no knots (comment: *"Might have resulted in a divide-by-zero"*), and the 2.4 conversion checks `KnotCount > 0` before dividing. The comment in `PushCurve` also says that identity curves have dimension 0.
- **Fix:** the dimension is 0 when `KnotCount` is 0. Curves with knots get the same dimension as before.

## Verification

[`examples/file_builder_curve_test.cpp`](../examples/file_builder_curve_test.cpp):
- **test 3:** `CurveMakeStaticDaK32fC32f` on memory filled with `0xAA`. Original: `Padding 0xaaaa (NOT initialized)`; fixed: `0x0000 (zero)`;
- **test 4:** an identity curve produced by `GrannyCompressCurve` with `DaK32fC32f` as identity type, given to the track group builder for the three curves of a track. Original: `CRASHED (integer division by zero)`; fixed: `accepted as identity`.

Both defects are still present in the official Granny **2.11** x64 DLL, according to a test run in the original analysis.

## Without changing Granny

- `Padding`: ignore it when comparing curves loaded from 2.4 files, and clear it before saving them.
- Identity curve: do not give the builder a `DaK32fC32f` curve without knots; give it a `DaIdentity` curve instead.
