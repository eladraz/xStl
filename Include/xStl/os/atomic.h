/*
 * Copyright (c) 2008-2026, Integrity Project Ltd. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * Redistributions of source code must retain the above copyright notice,
 * this list of conditions and the following disclaimer.
 *
 * Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * Neither the name of the Integrity Project nor the names of its contributors
 * may be used to endorse or promote products derived from this software
 * without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE
 */

#ifndef __TBA_STL_OS_ATOMIC_H
#define __TBA_STL_OS_ATOMIC_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file atomic.h
 * @brief Portable atomic operations on 32-bit and 64-bit integers (cAtomic).
 *
 * @details The operations are the ones the OS classes need: a load with
 *    acquire ordering, a store with release ordering, and an add that returns
 *    the new value. GCC and Clang use the __atomic builtins. MSVC uses the
 *    _Interlocked intrinsics: the store and the add are full barriers, and
 *    the load is a volatile read followed by a compiler barrier, which is an
 *    acquire load on x86 and x64. The operand type selects the width: 4 or 8
 *    bytes. Any other size is not supported. A 64-bit operand must be 8-byte
 *    aligned: on 32-bit x86 the Interlocked 64-bit functions are not atomic on
 *    a misaligned address, even though they do not fault.
 *
 * @author Elad Raz
 */

#include "xStl/types.h"

#if !defined(__GNUC__)
    // Declares the _Interlocked intrinsics and the Interlocked functions (after
    // types.h, which may already have pulled in windows.h)
    #include <intrin.h>
#endif

class cAtomic
{
public:
    /**
     * @brief Atomically read a value, with acquire ordering.
     *
     * @param location The variable to read.
     * @return The value of the variable.
     */
    template <typename T>
    static T load(const volatile T* location)
    {
    #if defined(__GNUC__)
        return __atomic_load_n(location, __ATOMIC_ACQUIRE);
    #else
        if (sizeof(T) == 8)
        {
            // A plain 64-bit read is not atomic on 32-bit x86
            return (T)InterlockedCompareExchange64((volatile LONGLONG*)location, 0, 0);
        }
        T value = *location;
        _ReadWriteBarrier();
        return value;
    #endif
    }

    /**
     * @brief Atomically write a value, with release ordering.
     *
     * @param location The variable to write.
     * @param value The new value.
     */
    template <typename T>
    static void store(volatile T* location, T value)
    {
    #if defined(__GNUC__)
        __atomic_store_n(location, value, __ATOMIC_RELEASE);
    #else
        if (sizeof(T) == 8)
        {
            InterlockedExchange64((volatile LONGLONG*)location, (LONGLONG)value);
        }
        else
        {
            _InterlockedExchange((volatile long*)location, (long)value);
        }
    #endif
    }

    /**
     * @brief Atomically add a (possibly negative) delta.
     *
     * @param location The variable to update.
     * @param delta The value to add.
     * @return The value of the variable after the addition.
     */
    template <typename T>
    static T addFetch(volatile T* location, T delta)
    {
    #if defined(__GNUC__)
        return __atomic_add_fetch(location, delta, __ATOMIC_ACQ_REL);
    #else
        if (sizeof(T) == 8)
        {
            LONGLONG previous = InterlockedExchangeAdd64(
                (volatile LONGLONG*)location, (LONGLONG)delta);
            return (T)(previous + (LONGLONG)delta);
        }
        long previous = _InterlockedExchangeAdd((volatile long*)location, (long)delta);
        return (T)(previous + (long)delta);
    #endif
    }
};

/**
 * @}
 */

#endif // __TBA_STL_OS_ATOMIC_H
