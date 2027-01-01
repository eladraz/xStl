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
#include <stdio.h>
#if defined(__linux__)
#include <dirent.h>
#endif

#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/atomic.h"
#include "xStl/os/thread.h"
#include "tests.h"

namespace {

// Static, because a detached thread may still run after its test has returned.
uint32 g_flag = 0;
uint32 g_countedRuns = 0;
uint32 g_gate = 0;

struct sRecord
{
    uint32 ran;
    uint64 id;
    uint32 depthResult;
};

void* setFlagRoutine(void* arg)
{
    sRecord* record = static_cast<sRecord*>(arg);
    record->ran = 1;
    return NULL;
}

void* recordIdRoutine(void* arg)
{
    sRecord* record = static_cast<sRecord*>(arg);
    record->id = cThread::getCurrentId();
    record->ran = 1;
    return NULL;
}

void* countRoutine(void* arg)
{
    (void)arg;
    cAtomic::addFetch(&g_countedRuns, 1u);
    return NULL;
}

void* flagRoutine(void* arg)
{
    (void)arg;
    cAtomic::store(&g_flag, 1u);
    return NULL;
}

#if defined(__linux__)
void* gateRoutine(void* arg)
{
    (void)arg;
    for (int i = 0; i < 5000 &&
         cAtomic::load(&g_gate) == 0; i++)
    {
        cOS::sleepMillisecond(1);
    }
    return NULL;
}
#endif

// One 4 KB frame per level. 32 levels need about 128 KB of stack.
uint32 deepRecurse(uint32 depth)
{
    volatile char frame[4096];
    frame[0] = (char)depth;
    if (depth == 0)
    {
        return 1;
    }
    return deepRecurse(depth - 1) + 1;
}

void* deepRoutine(void* arg)
{
    sRecord* record = static_cast<sRecord*>(arg);
    record->depthResult = deepRecurse(32);
    return NULL;
}

#if defined(__linux__)

// The number of threads of this process, from /proc/self/task.
int32 countTasks()
{
    DIR* dir = opendir("/proc/self/task");
    if (dir == NULL)
    {
        return -1;
    }
    int32 count = 0;
    while (struct dirent* entry = readdir(dir))
    {
        if (entry->d_name[0] != '.')
        {
            count++;
        }
    }
    closedir(dir);
    return count;
}

// The number of lines in /proc/self/maps (one per mapping).
int32 countMappings()
{
    FILE* maps = fopen("/proc/self/maps", "r");
    if (maps == NULL)
    {
        return -1;
    }
    int32 count = 0;
    int c;
    while ((c = fgetc(maps)) != EOF)
    {
        if (c == '\n')
        {
            count++;
        }
    }
    fclose(maps);
    return count;
}

#endif // __linux__

class cTestThread : public cTestObject
{
public:
    void testIdAndWait()
    {
        sRecord record = { 0, 0, 0 };
        cThread thread;
        TESTS_ASSERT(!thread.isJoinable());
        TESTS_ASSERT(thread.getId() == 0);
        TESTS_ASSERT(thread.tryExecute(recordIdRoutine, &record, 0) == 0);
        TESTS_ASSERT(thread.isJoinable());
        // The id is valid when tryExecute returns
        uint64 id = thread.getId();
        TESTS_ASSERT(id != 0);
        TESTS_ASSERT(id != cThread::getCurrentId());
        thread.wait();
        // wait returns after the routine, and it has seen its own id
        TESTS_ASSERT(record.ran == 1);
        TESTS_ASSERT(record.id == id);
        TESTS_ASSERT(!thread.isJoinable());
    }

    void testStartWhileRunning()
    {
        sRecord record = { 0, 0, 0 };
        cThread thread;
        TESTS_ASSERT(thread.tryExecute(setFlagRoutine, &record, 0) == 0);
        // A second start on the same object is refused, the first is kept
        TESTS_ASSERT(thread.tryExecute(setFlagRoutine, &record, 0) == -EINVAL);
        TESTS_ASSERT(thread.isJoinable());
        thread.wait();
        TESTS_ASSERT(record.ran == 1);
    }

    void testExecuteThrows()
    {
        // execute() reports the same failure as an exception
        sRecord record = { 0, 0, 0 };
        cThread thread;
        thread.execute(setFlagRoutine, &record);
        bool thrown = false;
        XSTL_TRY
        {
            thread.execute(setFlagRoutine, &record);
        }
        XSTL_CATCH(cException& e)
        {
            thrown = true;
        }
        TESTS_ASSERT(thrown);
        thread.wait();
    }

    void testStackSize()
    {
        // 1 MB requested. The recursion is 32 levels, which even at 8 KB per
        // frame (a conservative bound for debug builds with run-time checks)
        // takes a quarter of the stack.
        sRecord record = { 0, 0, 0 };
        cThread thread;
        const uint32 REQUESTED = 1024u * 1024;
        TESTS_ASSERT(thread.tryExecute(deepRoutine, &record, REQUESTED) == 0);
        thread.wait();
        TESTS_ASSERT(record.depthResult == 33);

#if !defined(WIN32)
        // A size below the system minimum is refused, with no thread started.
        cThread tiny;
        TESTS_ASSERT(tiny.tryExecute(setFlagRoutine, &record, 1) == -EINVAL);
        TESTS_ASSERT(!tiny.isJoinable());
        TESTS_ASSERT(tiny.getId() == 0);
#endif
    }

    void testDetach()
    {
        cAtomic::store(&g_flag, 0u);
        cThread thread;
        TESTS_ASSERT(thread.tryExecute(flagRoutine, NULL, 0) == 0);
        thread.detach();
        // The object is empty now
        TESTS_ASSERT(!thread.isJoinable());
        TESTS_ASSERT(thread.getId() == 0);
        thread.detach();
        thread.wait();
        // Bounded wait for the detached thread to finish its function
        for (int i = 0; i < 5000 &&
             cAtomic::load(&g_flag) == 0; i++)
        {
            cOS::sleepMillisecond(1);
        }
        TESTS_ASSERT(cAtomic::load(&g_flag) == 1);
    }

    void testStartDetachDestroy()
    {
        // The object is destroyed right after detach, so the new thread must
        // not touch it after tryExecute has returned.
        const uint32 ROUNDS = 2000;
        cAtomic::store(&g_countedRuns, 0u);
        for (uint32 i = 0; i < ROUNDS; i++)
        {
            // A thread keeps its stack until it exits. Without a bound, the
            // rounds pile up faster than the threads exit, and on Win32 (2 GB
            // of address space, 1 MB per stack) CreateThread fails. Every 32
            // starts, wait for the earlier threads to finish.
            if (i % 32 == 0)
            {
                for (int j = 0; j < 5000 &&
                     cAtomic::load(&g_countedRuns) < i; j++)
                {
                    cOS::sleepMillisecond(1);
                }
            }
            cThread* thread = new cThread();
            TESTS_ASSERT(thread->tryExecute(countRoutine, NULL, 0) == 0);
            thread->detach();
            delete thread;
        }
        for (int i = 0; i < 10000 &&
             cAtomic::load(&g_countedRuns) < ROUNDS; i++)
        {
            cOS::sleepMillisecond(1);
        }
        TESTS_ASSERT(cAtomic::load(&g_countedRuns) == ROUNDS);
    }

#if defined(__linux__)
    void testDestroyJoinableDoesNotLeak()
    {
        // Destroying a joinable object detaches its thread. A thread that is
        // only waited for is never released, so its stack mapping stays.
        const int32 ROUNDS = 200;
        cAtomic::store(&g_gate, 0u);
        int32 tasksBefore = countTasks();
        TESTS_ASSERT(tasksBefore > 0);
        {
            // Still running when the object is destroyed
            cThread thread;
            TESTS_ASSERT(thread.tryExecute(gateRoutine, NULL, 0) == 0);
        }
        cAtomic::store(&g_gate, 1u);
        for (int i = 0; i < 5000 && countTasks() > tasksBefore; i++)
        {
            cOS::sleepMillisecond(1);
        }
        TESTS_ASSERT(countTasks() <= tasksBefore);

        // Many short threads, each destroyed while joinable
        int32 mappingsBefore = countMappings();
        for (int32 i = 0; i < ROUNDS; i++)
        {
            cThread* thread = new cThread();
            TESTS_ASSERT(thread->tryExecute(countRoutine, NULL, 0) == 0);
            delete thread;
        }
        for (int i = 0; i < 10000 && countTasks() > tasksBefore; i++)
        {
            cOS::sleepMillisecond(1);
        }
        TESTS_ASSERT(countTasks() <= tasksBefore);
        // Released stacks are reused, so the mapping count stays close
        TESTS_ASSERT(countMappings() - mappingsBefore < ROUNDS / 2);
    }
#endif

    virtual void test()
    {
        testIdAndWait();
        testStartWhileRunning();
        testExecuteThrows();
        testStackSize();
        testDetach();
        testStartDetachDestroy();
#if defined(__linux__)
        testDestroyJoinableDoesNotLeak();
#endif
    }

    virtual cString getName() { return __FILE__; }
};

cTestThread g_testThread;

} // namespace
