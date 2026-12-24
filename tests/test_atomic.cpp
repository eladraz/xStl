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

#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/thread.h"
#include "xStl/os/atomic.h"
#include "tests.h"

namespace {

struct sCounterArgs
{
    uint32* counter;
    uint32 rounds;
};

void* addRoutine(void* arg)
{
    sCounterArgs* args = static_cast<sCounterArgs*>(arg);
    for (uint32 i = 0; i < args->rounds; i++)
    {
        cAtomic::addFetch(args->counter, 1u);
    }
    return NULL;
}

class cTestAtomic : public cTestObject
{
public:
    void testUint32()
    {
        uint32 value = 0;
        cAtomic::store(&value, 5u);
        TESTS_ASSERT(cAtomic::load(&value) == 5u);
        TESTS_ASSERT(cAtomic::addFetch(&value, 3u) == 8u);
        TESTS_ASSERT(cAtomic::load(&value) == 8u);
        // Wrap-around: adding 2^32 - 1 subtracts one
        TESTS_ASSERT(cAtomic::addFetch(&value, (uint32)0xFFFFFFFFu) == 7u);
    }

    void testInt32()
    {
        int32 value = 3;
        TESTS_ASSERT(cAtomic::addFetch(&value, -4) == -1);
        cAtomic::store(&value, (int32)-100);
        TESTS_ASSERT(cAtomic::load(&value) == -100);
    }

    void testUint64()
    {
        uint64 value = 0;
        cAtomic::store(&value, (uint64)0x123456789ABCull);
        TESTS_ASSERT(cAtomic::load(&value) == (uint64)0x123456789ABCull);
        // The carry crosses the 32-bit boundary
        cAtomic::store(&value, (uint64)0xFFFFFFFFull);
        TESTS_ASSERT(cAtomic::addFetch(&value, (uint64)1) == (uint64)0x100000000ull);
        TESTS_ASSERT(cAtomic::addFetch(&value, (uint64)0xFFFFFFFFFFFFFFFFull) ==
                     (uint64)0xFFFFFFFFull);
    }

    void testTwoThreads()
    {
        // Concurrent additions from two threads are not lost
        const uint32 ROUNDS = 100000;
        uint32 counter = 0;
        sCounterArgs args = { &counter, ROUNDS };
        cThread first;
        cThread second;
        first.execute(addRoutine, &args);
        second.execute(addRoutine, &args);
        first.wait();
        second.wait();
        TESTS_ASSERT(cAtomic::load(&counter) == 2 * ROUNDS);
    }

    virtual void test()
    {
        testUint32();
        testInt32();
        testUint64();
        testTwoThreads();
    }

    virtual cString getName() { return __FILE__; }
};

cTestAtomic g_testAtomic;

} // namespace
