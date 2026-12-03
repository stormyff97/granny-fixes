# Granny 2.9: `EndTrackGroup` leaves `InitialPlacement` and `LoopTranslation` uninitialized

Affects programs that **build animations** with the track group builder (`GrannyBeginTrackGroup` / `GrannyEndTrackGroup`): your own exporter, converter or file generator. The official exporter uses another path and is not affected. Loading files is not affected.

## Where

`granny_track_group_builder.cpp`, `EndTrackGroupInPlace` (called by `EndTrackGroup`).

## What goes wrong

- `EndTrackGroup` places the track group in memory from `AllocateSize`, through an aggregate allocator without `ZeroFill`, so the memory is **not cleared**.
- `EndTrackGroupInPlace` then writes every field except two:
  - `InitialPlacement` (a `transform`, 68 bytes);
  - `LoopTranslation` (3 `real32`).
- They keep whatever was on the heap. Effects:
  - files written from the track group differ at every run, CRC included;
  - meaningless data in `InitialPlacement`, returned by `GrannyGetTrackGroupInitialPlacement4x4`;
  - `LoopTranslation` is used by **constant extraction** root motion (`granny_controlled_animation.cpp`) if the caller does not set it.

The twin function `EndTrackGroupToArena`, used by the exporter, starts with `ZeroStructure(*TrackGroup)`. The two paths give different results for the same builder, so this is an omission, not a design choice.

## Fix

[`granny_track_group_builder.patch`](granny_track_group_builder.patch), against Granny 2.9.12: after the existing initialization of `Flags`, `PeriodicLoop` and `ExtendedData`, zero both fields, as `EndTrackGroupToArena` does:

```cpp
ZeroStructure(TrackGroup->InitialPlacement);
ZeroArray(3, TrackGroup->LoopTranslation);
```

- Zero, not identity: that is what the exporter writes, so files match the exporter's.
- An all-zero `transform` (`Flags = 0`) builds an identity matrix.
- If you need other values, set them after `EndTrackGroup`, as before.

## Verification

[`examples/file_builder_curve_test.cpp`](../examples/file_builder_curve_test.cpp), test 1: an allocator fills new memory with `0xAA`, then an empty track group is built.
- Original: `InitialPlacement NOT initialized, LoopTranslation NOT initialized`.
- Fixed: `zeroed, zeroed`.

The original analysis found the defect because generated test assets differed between two runs (13 files out of 17); with the fix, 0.

## Without changing Granny

Clear both fields right after `GrannyEndTrackGroup`:

```cpp
granny_track_group *Group = GrannyEndTrackGroup(Builder);
memset(&Group->InitialPlacement, 0, sizeof(Group->InitialPlacement));
memset(Group->LoopTranslation, 0, sizeof(Group->LoopTranslation));
```
