# Granny 2.9: `BeginFileInMemory` leaves `StringDatabaseCRC` uninitialized

Affects programs that **write** `.gr2` files in memory (`GrannyBeginFileInMemory`). Writing to disk (`GrannyBeginFile`) and loading are not affected.

## Where

`granny_file_builder.cpp`, `BeginFileInMemory`.

## What goes wrong

- `BeginFile` sets `Builder->StringDatabaseCRC = 0`. `BeginFileInMemory` repeats the same initialization line by line, except this one.
- The builder comes from an aggregate allocator without `ZeroFill`, so the field keeps whatever was on the heap.
- `EndFileToWriter` copies it into the file header (`StringDatabaseCRC`, offset 88 of a version 7 header), where 0 means "no string database". Effects:
  - files differ at every run (the file CRC does not, it only covers the sections);
  - the header claims a string database that does not exist.
- The runtime does not use the field when loading.

Granny **2.11** sets the field to 0 here: RAD fixed it after 2.9.12, according to a test run against the official 2.11 x64 DLL in the original analysis.

## Fix

[`granny_file_builder.patch`](granny_file_builder.patch), against Granny 2.9.12: one line, `Builder->StringDatabaseCRC = 0;`, as in `BeginFile`.

## Verification

[`examples/file_builder_curve_test.cpp`](../examples/file_builder_curve_test.cpp), test 2: with new memory filled with `0xAA`, a minimal file is written in memory and read back.
- Original: `StringDatabaseCRC 0xaaaaaaaa (NOT initialized)`.
- Fixed: `0x00000000 (zero)`.

## Without changing Granny

Call `GrannySetFileStringDatabaseCRC(Builder, 0)` right after `GrannyBeginFileInMemory`.
