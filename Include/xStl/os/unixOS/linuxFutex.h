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

#ifndef __TBA_STL_OS_UNIXOS_LINUXFUTEX_H
#define __TBA_STL_OS_UNIXOS_LINUXFUTEX_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file linuxFutex.h
 * @brief Raw Linux futex(2) operations on host addresses (cLinuxFutex).
 *
 * @details The operations pass the caller's op word, value, timeout and
 *    second address straight to the kernel, so a caller that emulates another
 *    process can serve a futex call on a word that lives in host memory.
 *    Linux only; the declarations are empty elsewhere.
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/os/osdef.h"

#if defined(__linux__)

/**
 * @brief A relative or absolute time for a futex operation.
 *
 * @details Whether the value is relative or absolute depends on the op word
 *    (FUTEX_WAIT is relative, FUTEX_WAIT_BITSET is absolute, and
 *    FUTEX_CLOCK_REALTIME selects CLOCK_REALTIME instead of CLOCK_MONOTONIC).
 */
struct cLinuxFutexTimeout
{
    int64 seconds;      ///< Seconds part.
    int64 nanoseconds;  ///< Nanoseconds part, 0 to 999999999.
};

/**
 * @brief Wrapper around the Linux futex system call.
 *
 * @details All functions return the raw kernel result: a value of zero or
 *    more on success (the number of woken waiters for the wake operations),
 *    and -errno on failure (-EAGAIN, -ETIMEDOUT, -EINTR, ...). Programming
 *    errors are not reported through the return value.
 */
class cLinuxFutex
{
public:
    /// Kernel futex op codes. OP_PRIVATE_FLAG and OP_CLOCK_REALTIME are
    /// flags that may be or-ed into any op word.
    enum {
        OP_WAIT = 0,
        OP_WAKE = 1,
        OP_REQUEUE = 3,
        OP_CMP_REQUEUE = 4,
        OP_WAKE_OP = 5,
        OP_WAIT_BITSET = 9,
        OP_WAKE_BITSET = 10,
        OP_PRIVATE_FLAG = 128,
        OP_CLOCK_REALTIME = 256
    };

    /**
     * @brief Sleep while *addr == expected (FUTEX_WAIT or FUTEX_WAIT_BITSET).
     *
     * @param addr The futex word in host memory.
     * @param expected The value the word must still have to sleep.
     * @param op The op word, for example OP_WAIT | OP_PRIVATE_FLAG.
     * @param timeout The timeout, or NULL to wait forever.
     *
     * @return 0 when woken, -EAGAIN if the value differs, -ETIMEDOUT on
     *    timeout, -EINTR when interrupted by a signal, or another -errno.
     */
    static int32 wait(uint32* addr, uint32 expected, int32 op,
                      const cLinuxFutexTimeout* timeout);

    /**
     * @brief Wake up to count waiters on addr (FUTEX_WAKE or FUTEX_WAKE_BITSET).
     *
     * @return The number of waiters woken, or -errno.
     */
    static int32 wake(uint32* addr, int32 count, int32 op);

    /**
     * @brief Issue any futex op with the kernel's argument layout.
     *
     * @details For the timeout ops (WAIT, WAIT_BITSET) the timeout is used.
     *    For the other ops the fourth argument is an integer (val2, the
     *    requeue count) and timeout must be NULL.
     *
     * @param addr The futex word (uaddr).
     * @param futexOp The op word.
     * @param val The first value (expected value, wake count or the like).
     * @param timeout The timeout for the timeout ops, otherwise NULL.
     * @param val2 The integer fourth argument for the other ops.
     * @param addr2 The second futex word (REQUEUE, CMP_REQUEUE and WAKE_OP).
     * @param val3 The compare value (CMP_REQUEUE) or the encoded FUTEX_OP
     *    word (WAKE_OP), or the bitset (WAIT_BITSET and WAKE_BITSET).
     *
     * @return The raw kernel result, or -errno.
     */
    static int32 op(uint32* addr, int32 futexOp, uint32 val,
                    const cLinuxFutexTimeout* timeout, uint32 val2,
                    uint32* addr2, uint32 val3);
};

#endif // __linux__

/** @} */
#endif // __TBA_STL_OS_UNIXOS_LINUXFUTEX_H
