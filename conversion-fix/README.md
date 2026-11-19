# Granny 2.9: pointer-conversion bug for 32-bit files loaded by 64-bit programs

## Where

`granny_platform_convert.cpp`, function `CopySubObjects`. This is the code Granny runs inside `GrannyReadEntireFile*` when the pointer size of the file differs from the program's. The log message is `Converting pointer size from 32 to 64. This is EXTREMELY SLOW!`.

## When it triggers

A **32-bit** `.gr2` loaded by a **64-bit** program, when the file contains at least one variant whose type pointer is valid but which carries no data:
- a `ReferenceToVariantArrayMember` with a valid type and **0 elements** (for example an empty `VertexData.Vertices`);
- a `VariantReferenceMember` with a valid type and a **null object** (for example an `ExtendedData` with a type and no object).

Files written by old exporters (2.4 era, 32-bit) are typical victims. The file on disk is correct: a 32-bit program loads it without conversion and the bug does not trigger.

## Mechanism

1. `ReadRestOfFileFromReaderPointerSize` (`granny_file.cpp`) loads the pointer fixups of the file and calls `PlatformConversion`. The conversion rebuilds every section in the 64-bit layout and rewrites the fixup array **in the same buffer**, with the new coordinates.
2. `WriteFixupsAndFlattenSections` assumes that the conversion produced exactly `PointerFixupArrayCount` fixups per section. It only checks it with an `Assert`, which is off in release builds.
3. In `CopySubObjects`, case `ReferenceToVariantArrayMember`, the type is copied, but its fixup is emitted only in the "array present" branch. With 0 elements no fixup is emitted for the type.
4. In case `VariantReferenceMember`, with a null object the type is neither copied nor re-emitted.
5. The section now has **one fixup less** than `PointerFixupArrayCount`. `FixupFileSectionPhase1` still applies `PointerFixupArrayCount` fixups, so the last entries of the buffer are the **original, untranslated** 32-bit fixups, applied to the 64-bit layout. A pointer gets written at an old `FromOffset`, inside the new data.

Effect:
- the type of that variant is lost (null after loading);
- a pointer is written at an arbitrary place of the converted data: a crash, or silently altered data, depending on where it lands.

The official Granny **2.9.12** x64 DLL and, very likely, the Granny **2.11** x64 DLL show the same behaviour: both crash on the sample file, while the patched library does not.

## Fix

Re-emit the fixup of the type pointer in both cases:
- **`VariantReferenceMember`, null object:** copy the type (or reuse it if already copied) and emit its fixup, exactly as the non-null branch does;
- **`ReferenceToVariantArrayMember`, empty array:** emit the type fixup in the `// Empty array` branch as well.

[`granny_platform_convert.patch`](granny_platform_convert.patch) contains **only the added lines**, with no context, against Granny **2.9.12**. To apply it:

```sh
cd <granny>/source
patch -p1 < granny_platform_convert.patch
```

If your copy differs and the patch does not apply, add the code by hand:
- **first hunk:** an `else` branch after the `if (GetPointerReferenceAt(... ReferencedObject))` block inside `case VariantReferenceMember:`;
- **second hunk:** at the end of the `// Empty array.  Size should be zero.` branch of `case ReferenceToVariantArrayMember:`.

Then rebuild your Granny library.

## Verification

- **Sample file:** a 32-bit `.gr2` from the 2.4 exporter (3ds Max 9) with an empty `VertexDatas[2].Vertices`.
  - Before: section 0 had 303 fixups and the conversion emitted 302. A triangle count of a bone binding contained the low 32 bits of an address, different on every run.
  - After: 303/303 fixups, triangle count 0, the `Vertices` type kept.
- **70 other files**, mostly 32-bit: the data tree loaded with the patch is **byte-identical** to the one without it. The patch only changes the result where the bug triggers.
