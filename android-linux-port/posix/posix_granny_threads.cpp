// ========================================================================
// granny-fixes: POSIX platform layer for Granny 2.9.12 (Android, Linux).
// New file, not part of the Granny SDK. Uses only POSIX / libc.
// SPDX-License-Identifier: MIT
// ========================================================================
#include "granny_threads.h"

#include <sched.h>

// Should always be the last header included
#include "granny_cpp_settings.h"
// Same version check as the SDK's own platform files.
#include "granny_version.h"
CompileAssert(ProductMajorVersion  == 2);
CompileAssert(ProductMinorVersion  == 9);
CompileAssert(ProductBuildNumber   == 12);

#define SubsystemCode ANSISubsystemLogMessage
USING_GRANNY_NAMESPACE;

// Yield gives up execution if any other threads want to run
void GRANNY
ThreadYieldToAny()
{
    sched_yield();
}
