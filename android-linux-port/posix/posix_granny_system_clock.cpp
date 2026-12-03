// ========================================================================
// granny-fixes: POSIX platform layer for Granny 2.9.12 (Android, Linux).
// New file, not part of the Granny SDK. Uses only POSIX / libc.
// SPDX-License-Identifier: MIT
// ========================================================================
#include "granny_system_clock.h"

#include "granny_assert.h"
#include "granny_log.h"
#include "granny_parameter_checking.h"

#include <string.h>
#include <time.h>

// Should always be the last header included
#include "granny_cpp_settings.h"
// Same version check as the SDK's own platform files.
#include "granny_version.h"
CompileAssert(ProductMajorVersion  == 2);
CompileAssert(ProductMinorVersion  == 9);
CompileAssert(ProductBuildNumber   == 12);

#define SubsystemCode ANSISubsystemLogMessage
USING_GRANNY_NAMESPACE;

// system_clock is an opaque 16-byte block: it holds the seconds and the
// nanoseconds of the monotonic clock, both 64-bit.
struct posix_clock_value
{
    int64 Seconds;
    int64 NanoSeconds;
};
CompileAssert(SizeOf(posix_clock_value) <= SizeOf(system_clock));

void GRANNY
RequeryTimerFrequency()
{
    // Nothing to do: CLOCK_MONOTONIC has a fixed resolution.
}

void GRANNY
GetSystemSeconds(system_clock* Result)
{
    CheckPointerNotNull(Result, return);

    struct timespec Now;
    Now.tv_sec = 0;
    Now.tv_nsec = 0;
    clock_gettime(CLOCK_MONOTONIC, &Now);

    posix_clock_value Value;
    Value.Seconds = (int64)Now.tv_sec;
    Value.NanoSeconds = (int64)Now.tv_nsec;

    memset(Result, 0, sizeof(*Result));
    memcpy(Result, &Value, sizeof(Value));
}

real32 GRANNY
GetSecondsElapsed(system_clock const& StartClock,
                  system_clock const& EndClock)
{
    posix_clock_value Start, End;
    memcpy(&Start, &StartClock, sizeof(Start));
    memcpy(&End, &EndClock, sizeof(End));

    // Difference in double: real32 is not precise enough for absolute seconds.
    double const Elapsed = (double)(End.Seconds - Start.Seconds) +
                           (double)(End.NanoSeconds - Start.NanoSeconds) * 1.0e-9;
    return (real32)Elapsed;
}
