# Granny 2.9: `LocalPoseFromWorldPose` writes bones outside the requested range

Affects any code that calls `GrannyLocalPoseFromWorldPose` or `GrannyLocalPoseFromWorldPoseNoScale` with `FirstBone > 0`, for example to rebuild the local transforms of only part of a skeleton. Calls with `FirstBone = 0` (the whole skeleton, or its first `BoneCount` bones) are not affected.

## Where

`granny_local_pose.cpp` (Granny 2.9.12):

- `LocalPoseFromWorldPoseNoScale`, line 817;
- `LocalPoseFromWorldPose`, line 875.

Both functions use the same loop:

```cpp
{for(int32x BoneIdx = FirstBone + BoneCount - 1; BoneIdx >= 0; --BoneIdx)
```

## What goes wrong

Both functions take the bone range `[FirstBone, FirstBone + BoneCount)` and validate exactly that range on entry (`FirstBone >= 0`, and the skeleton, the local pose and the world pose must hold at least `FirstBone + BoneCount` bones). The loop starts at the last bone of the range, but it runs down to bone 0 instead of stopping at `FirstBone`.

With `FirstBone > 0`, bones `0 .. FirstBone - 1` are recomputed from the world pose and their local transforms are overwritten. The world pose of those bones may be stale or uninitialised. Either way, the caller loses local transforms that it never asked the function to touch.

This is not an out-of-bounds write: every index written is between 0 and `FirstBone + BoneCount - 1`, and the entry checks guarantee that range is valid. The results for the requested bones are correct, because each bone is computed only from its own world matrix and its parent's. The only effect is the extra writes.

Every other range-based pose function in Granny honours `FirstBone`: `granny_local_pose.cpp` lines 180 and 343, `granny_world_pose.cpp` lines 316, 383, 452, 503, 545 and 589, `granny_controlled_pose.cpp` line 75, and `granny_controlled_animation.cpp` lines 236 and 485. Nothing inside Granny calls these two functions, so no library code relies on the extra writes.

## Fix

[`granny_local_pose.patch`](granny_local_pose.patch): in both loops, stop at `FirstBone`.

```cpp
// granny-fixes: stop at FirstBone; the original loop ran down to bone 0 and overwrote bones outside [FirstBone, FirstBone + BoneCount).
{for(int32x BoneIdx = FirstBone + BoneCount - 1; BoneIdx >= FirstBone; --BoneIdx)
```

With `FirstBone = 0` the loop visits the same bones in the same order, so existing callers get the same bytes. The interface and the entry checks do not change.

## Verification

[`examples/local_pose_first_bone_test.cpp`](../examples/local_pose_first_bone_test.cpp) runs two tests on both functions.

- **Two bones.** Only bone 1 is requested. Bone 0 carries a marker transform and must stay untouched.
- **Forty bones.** The world matrices are generic: rotation, non-uniform and negative scale, shear and translation. The test runs 200 random ranges. Bones inside each range must match a full call (`FirstBone = 0`) bit for bit. Bones outside must keep their marker. The test also prints a fingerprint of the full call, which must be the same with and without the fix.

Results (Linux build of Granny 2.9.12; exit code 1 = defect, 0 = fixed):

| Library | Two bones | 200 ranges, both functions | Full-call fingerprint | Exit |
|---|---|---|---|---|
| unpatched | bone 0 overwritten with (5, 6, 7) | 3714 bones outside the range overwritten, in 197 of 200 calls; 0 bones inside the range differ | `b7b81fa00ed2528a` / `af69c2e30408efc4` | 1 |
| patched | bone 0 untouched (123, 0, 0) | 0 bones overwritten; 0 bones inside the range differ | `b7b81fa00ed2528a` / `af69c2e30408efc4` | 0 |

The only calls that were not damaged without the fix are those whose random range started at bone 0.

The official Windows x64 DLLs have the same defect. The same test was built with MSVC against their import libraries. These are binaries, so there is no patched build to compare.

| DLL | Two bones | 200 ranges, both functions | Exit |
|---|---|---|---|
| Granny 2.9.12 `granny2_x64.dll` (SDK) | bone 0 overwritten with (5, 6, 7) | 3714 bones outside the range overwritten, in 197 of 200 calls; 0 bones inside the range differ | 1 |
| Granny 2.11 `granny2_x64.dll` | bone 0 overwritten with (5, 6, 7) | 3714 bones outside the range overwritten, in 197 of 200 calls; 0 bones inside the range differ | 1 |

The full-call fingerprints depend on the build (compiler and floating-point code), so they differ from the Linux ones. They only need to match between the patched and unpatched versions of the same build.

## Without changing Granny

Run the function on a scratch `granny_local_pose` with the same bone count, then copy back only the transforms of bones `FirstBone .. FirstBone + BoneCount - 1`.
