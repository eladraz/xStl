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

// System headers come before xStl/types.h, which defines the 'uint' macro.
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <time.h>
#if defined(__APPLE__) && defined(__has_include)
    #if __has_include(<os/os_sync_wait_on_address.h>)
        #include <os/os_sync_wait_on_address.h>
        #define XSTL_FUTEX_OS_SYNC 1
    #endif
#endif

#include "xStl/types.h"
#include "xStl/os/futex.h"

#if defined(__linux__)
#include "xStl/os/unixOS/linuxFutex.h"

/*
 * Linux: the kernel futex, process-private. Only the timeout conversion and the
 * return mapping are done here; the raw call is in cLinuxFutex.
 */
cFutex::WaitResult cFutex::wait(volatile uint32* addr, uint32 expected,
                                int64 timeoutNs)
{
    cLinuxFutexTimeout ts;
    const cLinuxFutexTimeout* pts = NULL;
    if (timeoutNs >= 0)
    {
        ts.seconds = timeoutNs / 1000000000;
        ts.nanoseconds = timeoutNs % 1000000000;
        pts = &ts;
    }
    int32 rc = cLinuxFutex::wait((uint32*)addr, expected,
                                 cLinuxFutex::OP_WAIT | cLinuxFutex::OP_PRIVATE_FLAG,
                                 pts);
    return (rc == -ETIMEDOUT) ? RESULT_TIMEOUT : RESULT_OK;
}

void cFutex::wakeOne(volatile uint32* addr)
{
    cLinuxFutex::wake((uint32*)addr, 1,
                      cLinuxFutex::OP_WAKE | cLinuxFutex::OP_PRIVATE_FLAG);
}

void cFutex::wakeAll(volatile uint32* addr)
{
    cLinuxFutex::wake((uint32*)addr, INT_MAX,
                      cLinuxFutex::OP_WAKE | cLinuxFutex::OP_PRIVATE_FLAG);
}

#elif defined(__APPLE__)

/*
 * The private __ulock calls, used by libc++ since macOS 10.12. They are the
 * fallback when os_sync_wait_on_address is missing from the SDK or the host
 * is older than macOS 14.4.
 */
extern "C" int __ulock_wait(uint32_t operation, void* addr, uint64_t value,
                            uint32_t timeout_us);
extern "C" int __ulock_wake(uint32_t operation, void* addr, uint64_t wake_value);

#define XSTL_UL_COMPARE_AND_WAIT 1u
#define XSTL_ULF_WAKE_ALL 0x00000100u
#define XSTL_ULF_NO_ERRNO 0x01000000u

cFutex::WaitResult cFutex::wait(volatile uint32* addr, uint32 expected,
                                int64 timeoutNs)
{
#if defined(XSTL_FUTEX_OS_SYNC)
    if (__builtin_available(macOS 14.4, *))
    {
        int rc;
        if (timeoutNs < 0)
        {
            rc = os_sync_wait_on_address((void*)addr, expected, sizeof(uint32),
                                         OS_SYNC_WAIT_ON_ADDRESS_NONE);
        }
        else
        {
            // A zero timeout would mean "now" for some SDK versions: wait 1 ns.
            uint64 ns = (timeoutNs == 0) ? 1 : (uint64)timeoutNs;
            rc = os_sync_wait_on_address_with_timeout(
                (void*)addr, expected, sizeof(uint32),
                OS_SYNC_WAIT_ON_ADDRESS_NONE, OS_CLOCK_MACH_ABSOLUTE_TIME, ns);
        }
        if (rc < 0 && errno == ETIMEDOUT)
        {
            return RESULT_TIMEOUT;
        }
        return RESULT_OK;
    }
#endif

    // __ulock_wait takes microseconds, and 0 means "forever". Round up, use at
    // least 1 us, and when the timeout does not fit in 32 bits return an early
    // (spurious) wake-up, which the callers already handle by re-checking.
    uint32 timeoutUs = 0;
    if (timeoutNs >= 0)
    {
        uint64 us = ((uint64)timeoutNs + 999) / 1000;
        if (us == 0)
        {
            us = 1;
        }
        if (us > 0xffffffffull)
        {
            __ulock_wait(XSTL_UL_COMPARE_AND_WAIT | XSTL_ULF_NO_ERRNO,
                         (void*)addr, expected, 0xffffffffu);
            return RESULT_OK;
        }
        timeoutUs = (uint32)us;
    }
    int rc = __ulock_wait(XSTL_UL_COMPARE_AND_WAIT | XSTL_ULF_NO_ERRNO,
                          (void*)addr, expected, timeoutUs);
    return (rc == -ETIMEDOUT) ? RESULT_TIMEOUT : RESULT_OK;
}

void cFutex::wakeOne(volatile uint32* addr)
{
#if defined(XSTL_FUTEX_OS_SYNC)
    if (__builtin_available(macOS 14.4, *))
    {
        os_sync_wake_by_address_any((void*)addr, sizeof(uint32),
                                    OS_SYNC_WAKE_BY_ADDRESS_NONE);
        return;
    }
#endif
    // -ENOENT (nobody waiting) is not an error.
    __ulock_wake(XSTL_UL_COMPARE_AND_WAIT | XSTL_ULF_NO_ERRNO, (void*)addr, 0);
}

void cFutex::wakeAll(volatile uint32* addr)
{
#if defined(XSTL_FUTEX_OS_SYNC)
    if (__builtin_available(macOS 14.4, *))
    {
        os_sync_wake_by_address_all((void*)addr, sizeof(uint32),
                                    OS_SYNC_WAKE_BY_ADDRESS_NONE);
        return;
    }
#endif
    __ulock_wake(XSTL_UL_COMPARE_AND_WAIT | XSTL_ULF_NO_ERRNO | XSTL_ULF_WAKE_ALL,
                 (void*)addr, 0);
}

#else

#error "cFutex: no wait-on-address primitive"

#endif
