// ========================================================================
// granny-fixes: POSIX platform layer for Granny 2.9.12 (Android, Linux).
// New file, not part of the Granny SDK. Uses only POSIX / libc.
// SPDX-License-Identifier: MIT
// ========================================================================
// RAD atomics implemented with the clang/gcc __atomic builtins.
// Sequentially consistent everywhere: the strongest ordering, and Granny only
// uses them for the allocator lock (rrAtomicCAS32 and rrAtomicStoreRelease32
// in granny_memory.cpp).
#include "rrAtomics.h"

RADDEFFUNC void RADLINK rrAtomicMemoryBarrierFull( void )
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

U32 rrAtomicLoadAcquire32(U32 volatile const * ptr)
{
    return __atomic_load_n((U32 const *)ptr, __ATOMIC_SEQ_CST);
}

U64 rrAtomicLoadAcquire64(U64 volatile const * ptr)
{
    return __atomic_load_n((U64 const *)ptr, __ATOMIC_SEQ_CST);
}

void rrAtomicStoreRelease32(U32 volatile * ptr, U32 val)
{
    __atomic_store_n((U32 *)ptr, val, __ATOMIC_SEQ_CST);
}

void rrAtomicStoreRelease64(U64 volatile * ptr, U64 val)
{
    __atomic_store_n((U64 *)ptr, val, __ATOMIC_SEQ_CST);
}

// Windows style: returns the previous value.
U32 rrAtomicCmpXchg32(U32 volatile * pDestVal, U32 newVal, U32 compareVal)
{
    U32 Expected = compareVal;
    __atomic_compare_exchange_n((U32 *)pDestVal, &Expected, newVal, 0,
                                __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return Expected;
}

U64 rrAtomicCmpXchg64(U64 volatile * pDestVal, U64 newVal, U64 compareVal)
{
    U64 Expected = compareVal;
    __atomic_compare_exchange_n((U64 *)pDestVal, &Expected, newVal, 0,
                                __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return Expected;
}

// On failure, *pOldVal receives the current value.
rrbool rrAtomicCAS32(U32 volatile * pDestVal, U32 * pOldVal, U32 newVal)
{
    return __atomic_compare_exchange_n((U32 *)pDestVal, pOldVal, newVal, 0,
                                       __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ? 1 : 0;
}

rrbool rrAtomicCAS64(U64 volatile * pDestVal, U64 * pOldVal, U64 newVal)
{
    return __atomic_compare_exchange_n((U64 *)pDestVal, pOldVal, newVal, 0,
                                       __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ? 1 : 0;
}

U32 rrAtomicExchange32(U32 volatile * pDestVal, U32 newVal)
{
    return __atomic_exchange_n((U32 *)pDestVal, newVal, __ATOMIC_SEQ_CST);
}

U64 rrAtomicExchange64(U64 volatile * pDestVal, U64 newVal)
{
    return __atomic_exchange_n((U64 *)pDestVal, newVal, __ATOMIC_SEQ_CST);
}

U32 rrAtomicAddExchange32(U32 volatile * pDestVal, S32 incVal)
{
    return __atomic_fetch_add((U32 *)pDestVal, (U32)incVal, __ATOMIC_SEQ_CST);
}

U64 rrAtomicAddExchange64(U64 volatile * pDestVal, S64 incVal)
{
    return __atomic_fetch_add((U64 *)pDestVal, (U64)incVal, __ATOMIC_SEQ_CST);
}
