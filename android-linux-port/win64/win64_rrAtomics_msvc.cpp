// ========================================================================
// granny-fixes: RAD atomics for Win64 (MSVC x64), compiler intrinsics only.
// New file, not part of the Granny SDK.
// SPDX-License-Identifier: MIT
//
// The SDK builds winxx/win32_rrAtomics.cpp plus win64_rrAtomics_x64.asm,
// which some source packages lack (winxx/win64/win64_rrAtomics.cpp only
// holds two comment lines). This file implements the same functions with
// intrinsics, with the signatures of rrAtomics.h.
//
// Mind the signature of rrAtomicCAS32: (destination, pointer to the expected
// value, new value), returning true/false. It is NOT the signature of
// InterlockedCompareExchange. Granny uses it for the allocator lock
// (granny_memory.cpp): with a wrong signature the lock does not work.
// ========================================================================
#include "rrAtomics.h"
#include <intrin.h>

RADDEFFUNC void RADLINK rrAtomicMemoryBarrierFull( void )
{
    _mm_mfence();
}

// On x64 loads are already "acquire" and stores "release": it is enough to
// keep the compiler from reordering them (volatile access, /volatile:ms).
U32 rrAtomicLoadAcquire32(U32 volatile const * ptr)
{
    return *ptr;
}

U64 rrAtomicLoadAcquire64(U64 volatile const * ptr)
{
    return *ptr;
}

void rrAtomicStoreRelease32(U32 volatile * ptr, U32 val)
{
    *ptr = val;
}

void rrAtomicStoreRelease64(U64 volatile * ptr, U64 val)
{
    *ptr = val;
}

// Windows style: returns the previous value.
U32 rrAtomicCmpXchg32(U32 volatile * pDestVal, U32 newVal, U32 compareVal)
{
    return (U32)_InterlockedCompareExchange((long volatile *)pDestVal, (long)newVal, (long)compareVal);
}

U64 rrAtomicCmpXchg64(U64 volatile * pDestVal, U64 newVal, U64 compareVal)
{
    return (U64)_InterlockedCompareExchange64((__int64 volatile *)pDestVal, (__int64)newVal, (__int64)compareVal);
}

// On failure, *pOldVal receives the current value.
rrbool rrAtomicCAS32(U32 volatile * pDestVal, U32 * pOldVal, U32 newVal)
{
    U32 Expected = *pOldVal;
    U32 Found = (U32)_InterlockedCompareExchange((long volatile *)pDestVal, (long)newVal, (long)Expected);
    if (Found == Expected)
    {
        return 1;
    }
    *pOldVal = Found;
    return 0;
}

rrbool rrAtomicCAS64(U64 volatile * pDestVal, U64 * pOldVal, U64 newVal)
{
    U64 Expected = *pOldVal;
    U64 Found = (U64)_InterlockedCompareExchange64((__int64 volatile *)pDestVal, (__int64)newVal, (__int64)Expected);
    if (Found == Expected)
    {
        return 1;
    }
    *pOldVal = Found;
    return 0;
}

U32 rrAtomicExchange32(U32 volatile * pDestVal, U32 newVal)
{
    return (U32)_InterlockedExchange((long volatile *)pDestVal, (long)newVal);
}

U64 rrAtomicExchange64(U64 volatile * pDestVal, U64 newVal)
{
    return (U64)_InterlockedExchange64((__int64 volatile *)pDestVal, (__int64)newVal);
}

// Returns the value BEFORE the addition.
U32 rrAtomicAddExchange32(U32 volatile * pDestVal, S32 incVal)
{
    return (U32)_InterlockedExchangeAdd((long volatile *)pDestVal, (long)incVal);
}

U64 rrAtomicAddExchange64(U64 volatile * pDestVal, S64 incVal)
{
    return (U64)_InterlockedExchangeAdd64((__int64 volatile *)pDestVal, (__int64)incVal);
}
