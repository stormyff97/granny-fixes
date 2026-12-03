// ========================================================================
// granny-fixes: POSIX platform layer for Granny 2.9.12 (Android, Linux).
// New file, not part of the Granny SDK. Uses only POSIX / libc.
// SPDX-License-Identifier: MIT
// ========================================================================
// File reader on stdio. Note: files inside an Android APK cannot be opened
// with fopen. Load them in memory and use GrannyReadEntireFileFromMemory;
// this reader only serves real file system paths.
#include "granny_assert.h"
#include "granny_file_reader.h"
#include "granny_log.h"
#include "granny_memory.h"
#include "granny_memory_ops.h"
#include "granny_parameter_checking.h"

#include <stdio.h>

// Should always be the last header included
#include "granny_cpp_settings.h"
// Same version check as the SDK's own platform files.
#include "granny_version.h"
CompileAssert(ProductMajorVersion  == 2);
CompileAssert(ProductMinorVersion  == 9);
CompileAssert(ProductBuildNumber   == 12);

#define SubsystemCode FileReadingLogMessage
USING_GRANNY_NAMESPACE;

BEGIN_GRANNY_NAMESPACE;

struct posix_file_reader
{
    file_reader Base;
    FILE*       Handle;
};

END_GRANNY_NAMESPACE;

static CALLBACK_FN(void)
PosixCloseFileReader(file_reader* ReaderInit)
{
    posix_file_reader* Reader = (posix_file_reader*)ReaderInit;

    if (Reader)
    {
        if (Reader->Handle)
        {
            if (fclose(Reader->Handle) != 0)
            {
                Log0(WarningLogMessage, SubsystemCode, "fclose failed on file reader");
            }
        }

        Deallocate(Reader);
    }
}

static CALLBACK_FN(int32x)
PosixReadAtMost(file_reader* ReaderInit, int32x FilePosition,
                  int32x UInt8Count, void* Buffer)
{
    CheckPointerNotNull(ReaderInit, return 0);
    CheckCondition(Buffer || UInt8Count == 0, return 0);
    CheckCondition(FilePosition >= 0, return 0);
    CheckCondition(UInt8Count >= 0, return 0);

    posix_file_reader& Reader = *((posix_file_reader*)ReaderInit);
    CheckPointerNotNull(Reader.Handle, return 0);

    if (UInt8Count == 0)
        return 0;

    if (fseek(Reader.Handle, (long)FilePosition, SEEK_SET) != 0)
    {
        Log1(WarningLogMessage, SubsystemCode,
             "Unable to seek to offset %d", FilePosition);
        return 0;
    }

    return (int32x)fread(Buffer, 1, (size_t)UInt8Count, Reader.Handle);
}

static CALLBACK_FN(bool)
PosixGetReaderSize(file_reader* ReaderInit, int32x* ResultSize)
{
    CheckPointerNotNull(ReaderInit, return false);
    CheckPointerNotNull(ResultSize, return false);

    posix_file_reader& Reader = *((posix_file_reader*)ReaderInit);
    CheckPointerNotNull(Reader.Handle, return false);

    if (fseek(Reader.Handle, 0, SEEK_END) != 0)
        return false;

    long const Size = ftell(Reader.Handle);
    if (Size < 0 || Size > 0x7FFFFFFFL)
        return false;

    *ResultSize = (int32x)Size;
    return true;
}

file_reader* GRANNY
CreatePlatformFileReaderInternal(char const* FileNameToOpen)
{
    CheckPointerNotNull(FileNameToOpen, return 0);

    FILE* Handle = fopen(FileNameToOpen, "rb");
    if (!Handle)
    {
        Log1(WarningLogMessage, SubsystemCode,
             "Unable to open %s for reading", FileNameToOpen);
        return 0;
    }

    posix_file_reader* Reader = Allocate(posix_file_reader, AllocationUnknown);
    if (!Reader)
    {
        fclose(Handle);
        return 0;
    }

    ZeroStructure(*Reader);
    Reader->Handle = Handle;
    InitializeFileReader(PosixCloseFileReader,
                         PosixReadAtMost,
                         PosixGetReaderSize,
                         Reader->Base);

    return (file_reader*)Reader;
}

open_file_reader_callback* GRANNY OpenFileReaderCallback = CreatePlatformFileReaderInternal;
