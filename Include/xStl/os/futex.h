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

#ifndef __TBA_STL_OS_FUTEX_H
#define __TBA_STL_OS_FUTEX_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file futex.h
 * @brief Portable wait-on-address primitive (cFutex).
 *
 * @details cFutex sleeps a thread while a 32-bit word has a given value and
 *    wakes the sleepers from another thread. It is process-private. The
 *    implementation is the kernel futex on Linux, os_sync_wait_on_address
 *    (or the __ulock fallback) on macOS, and WaitOnAddress on Windows.
 *    A caller always re-checks the word after wait() returns, because the
 *    primitive can return early (value changed before the sleep, a signal, or
 *    a spurious wake-up).
 *
 *    The raw Linux futex operations are in unixOS/linuxFutex.h (cLinuxFutex).
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/os/osdef.h"

/**
 * @brief Sleep and wake threads on the value of a 32-bit word.
 */
class cFutex
{
public:
    /**
     * @brief The result of wait(). The names are not WAIT_TIMEOUT, which is a
     *    Windows macro (winbase.h) that would replace the enumerator.
     */
    enum WaitResult {
        RESULT_OK = 0,        ///< Woken, value already different, or spurious.
        RESULT_TIMEOUT = 1    ///< The timeout expired.
    };

    /**
     * @brief Sleep while *addr == expected.
     *
     * @param addr The 32-bit word to wait on. Must be 4-byte aligned.
     * @param expected The value the word must still have to sleep.
     * @param timeoutNs The relative timeout in nanoseconds, 0 for no wait, or
     *    a negative value to wait forever.
     *
     * @return RESULT_OK when woken, when the value differed at the call, or on
     *    a spurious wake-up. RESULT_TIMEOUT when timeoutNs expired first. The
     *    caller must re-check the word in either case.
     */
    static WaitResult wait(volatile uint32* addr, uint32 expected,
                           int64 timeoutNs = -1);

    /**
     * @brief Wake one thread sleeping in wait() on addr. Does nothing when no
     *    thread sleeps there.
     */
    static void wakeOne(volatile uint32* addr);

    /**
     * @brief Wake every thread sleeping in wait() on addr.
     */
    static void wakeAll(volatile uint32* addr);
};

/** @} */
#endif // __TBA_STL_OS_FUTEX_H
