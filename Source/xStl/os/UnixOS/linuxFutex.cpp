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
#include <stdint.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "xStl/types.h"
#include "xStl/os/unixOS/linuxFutex.h"

#if defined(__linux__)

/*
 * One raw futex(2) call. The kernel returns -1 with errno on failure, which
 * is reported as -errno.
 */
static int32 rawFutex(uint32* addr, int32 futexOp, uintptr_t arg4, uint32 val,
                      uint32* addr2, uint32 val3)
{
    long rc = syscall(SYS_futex, (long)(uintptr_t)addr, (long)futexOp,
                      (long)val, (long)arg4, (long)(uintptr_t)addr2,
                      (long)val3);
    if (rc < 0)
    {
        return -errno;
    }
    return (int32)rc;
}

/*
 * Convert the portable timeout to the host timespec. The kernel reads it
 * during the call only, so the caller's stack object is enough.
 */
static uintptr_t makeTimeout(const cLinuxFutexTimeout* timeout, struct timespec* ts)
{
    ts->tv_sec = (time_t)timeout->seconds;
    ts->tv_nsec = (long)timeout->nanoseconds;
    return (uintptr_t)ts;
}

int32 cLinuxFutex::wait(uint32* addr, uint32 expected, int32 op,
                   const cLinuxFutexTimeout* timeout)
{
    struct timespec ts;
    uintptr_t arg4 = 0;
    if (timeout != NULL)
    {
        arg4 = makeTimeout(timeout, &ts);
    }
    return rawFutex(addr, op, arg4, expected, NULL, 0);
}

int32 cLinuxFutex::wake(uint32* addr, int32 count, int32 op)
{
    return rawFutex(addr, op, 0, (uint32)count, NULL, 0);
}

int32 cLinuxFutex::op(uint32* addr, int32 futexOp, uint32 val,
                 const cLinuxFutexTimeout* timeout, uint32 val2,
                 uint32* addr2, uint32 val3)
{
    struct timespec ts;
    uintptr_t arg4 = (uintptr_t)val2;
    if (timeout != NULL)
    {
        arg4 = makeTimeout(timeout, &ts);
    }
    return rawFutex(addr, futexOp, arg4, val, addr2, val3);
}

#endif // __linux__
