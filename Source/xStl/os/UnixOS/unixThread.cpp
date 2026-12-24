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

/*
 * thread.cpp
 *
 * POSIX implementation file (Linux and macOS).
 *
 * On Linux and macOS, tryExecute() does not return until the new thread has
 * published its own id (getId() is valid on return, and it equals what
 * getCurrentId() reports inside the thread). The handshake uses the cFutex
 * wait-on-address primitive.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come before xStl/types.h, which defines the 'uint' macro.
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/os/osdef.h"
#include "xStl/os/thread.h"
#include "xStl/os/futex.h"

namespace {

#if defined(PTHREAD_STACK_MIN)
const size_t MIN_STACK_SIZE = PTHREAD_STACK_MIN;
#else
// Not every platform exposes the macro. 16 KB is the minimum on Linux and macOS.
const size_t MIN_STACK_SIZE = 16384;
#endif

#if defined(__linux__) || defined(__APPLE__)

/// The record the parent keeps on its stack until the child has published
/// its id. The child never touches it after setting ready.
struct sStartBlock
{
    ThreadRoutine routine;
    void* args;
    uint64 id;
    uint32 ready;
};

void* startTrampoline(void* param)
{
    sStartBlock* block = static_cast<sStartBlock*>(param);
    ThreadRoutine routine = block->routine;
    void* args = block->args;
    uint32* ready = &block->ready;

    // Publish the id, then the flag. The wake uses only the address, which
    // the kernel does not dereference for a private futex.
    block->id = cThread::getCurrentId();
    __atomic_store_n(ready, 1u, __ATOMIC_RELEASE);
    cFutex::wakeOne(ready);

    return routine(args);
}

#endif // __linux__ || __APPLE__

} // namespace

cThread::~cThread()
{
    // A thread that nobody waited for is detached, so it frees its resources
    // when it ends.
    if (m_joinable)
    {
        pthread_detach(m_thread);
    }
}

int32 cThread::tryExecute(ThreadRoutine routine, void* args, uint32 stackSize)
{
    if (m_joinable || routine == NULL)
    {
        return -EINVAL;
    }

    pthread_attr_t attr;
    int rc = pthread_attr_init(&attr);
    if (rc != 0)
    {
        return -rc;
    }
    if (stackSize != 0)
    {
        // Refuse the size before rounding: on a system whose page is at least
        // the minimum, rounding a tiny request up would make it acceptable.
        if ((size_t)stackSize < MIN_STACK_SIZE)
        {
            pthread_attr_destroy(&attr);
            return -EINVAL;
        }
        // Round up to whole pages.
        size_t page = (size_t)sysconf(_SC_PAGESIZE);
        size_t size = ((size_t)stackSize + page - 1) / page * page;
        rc = pthread_attr_setstacksize(&attr, size);
        if (rc != 0)
        {
            pthread_attr_destroy(&attr);
            return -rc;
        }
    }

#if defined(__linux__) || defined(__APPLE__)
    sStartBlock block;
    block.routine = routine;
    block.args = args;
    block.id = 0;
    block.ready = 0;

    rc = pthread_create(&m_thread, &attr, &startTrampoline, &block);
    pthread_attr_destroy(&attr);
    if (rc != 0)
    {
        return -rc;
    }
    m_joinable = true;

    // Sleep only while the flag is 0, so there is no lost wake-up.
    while (__atomic_load_n(&block.ready, __ATOMIC_ACQUIRE) == 0)
    {
        cFutex::wait(&block.ready, 0);
    }
    m_id = block.id;
#else
    rc = pthread_create(&m_thread, &attr, routine, args);
    pthread_attr_destroy(&attr);
    if (rc != 0)
    {
        return -rc;
    }
    m_joinable = true;
    m_id = 0;
#endif
    return 0;
}

void cThread::wait()
{
    if (!m_joinable)
        return;

    /* POSIX implementation */
    pthread_join(m_thread, NULL);
    m_thread = INVALID_THREAD_HANDLE;
    m_joinable = false;
}

void cThread::kill()
{
    if (!m_joinable)
        return;

    /* POSIX implementation */
    pthread_cancel(m_thread);
    pthread_join(m_thread, NULL);
    m_thread = INVALID_THREAD_HANDLE;
    m_joinable = false;
}

void cThread::detach()
{
    if (!m_joinable)
        return;

    pthread_detach(m_thread);
    m_thread = INVALID_THREAD_HANDLE;
    m_joinable = false;
    m_id = 0;
}

uint64 cThread::getCurrentId()
{
#if defined(__linux__)
    return (uint64)(uint32)syscall(SYS_gettid);
#elif defined(__APPLE__)
    __uint64_t id = 0;
    pthread_threadid_np(NULL, &id);
    return (uint64)id;
#else
    return 0;
#endif
}

cOSDef::threadHandle cThread::getCurrentThreadHandle()
{
    return pthread_self();
}


void cThread::terminate()
{
    pthread_exit(NULL);
}
