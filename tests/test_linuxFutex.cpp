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
#include <time.h>

#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/thread.h"
#include "tests.h"

#if defined(__linux__)

#include "xStl/os/unixOS/linuxFutex.h"

namespace {

const int32 WAIT_PRIVATE = cLinuxFutex::OP_WAIT | cLinuxFutex::OP_PRIVATE_FLAG;
const int32 WAKE_PRIVATE = cLinuxFutex::OP_WAKE | cLinuxFutex::OP_PRIVATE_FLAG;
const int32 CMP_REQUEUE_PRIVATE = cLinuxFutex::OP_CMP_REQUEUE | cLinuxFutex::OP_PRIVATE_FLAG;
const int32 WAKE_OP_PRIVATE = cLinuxFutex::OP_WAKE_OP | cLinuxFutex::OP_PRIVATE_FLAG;
const int32 WAIT_BITSET_REALTIME = cLinuxFutex::OP_WAIT_BITSET |
    cLinuxFutex::OP_PRIVATE_FLAG | cLinuxFutex::OP_CLOCK_REALTIME;

// FUTEX_WAKE_OP operation and comparison codes from the kernel.
enum { FX_OP_SET = 0, FX_CMP_EQ = 0 };

// Encode the kernel's FUTEX_OP(op, oparg, cmp, cmparg) word.
uint32 encodeWakeOp(uint32 op, uint32 cmp, uint32 oparg, uint32 cmparg)
{
    return ((op & 0xf) << 28) | ((cmp & 0xf) << 24) |
           ((oparg & 0xfff) << 12) | (cmparg & 0xfff);
}

uint64 nowNs(clockid_t clock)
{
    struct timespec ts;
    clock_gettime(clock, &ts);
    return (uint64)ts.tv_sec * 1000000000ull + (uint64)ts.tv_nsec;
}

// Ping-pong: the thread whose id equals 'mine' may advance the shared word.
// Each round stores the other id and wakes the peer.
void handoff(uint32* word, uint32 mine, uint32 rounds)
{
    for (uint32 i = 0; i < rounds; i++)
    {
        uint32 seen = __atomic_load_n(word, __ATOMIC_ACQUIRE);
        while (seen != mine)
        {
            cLinuxFutex::wait(word, seen, WAIT_PRIVATE, NULL);
            seen = __atomic_load_n(word, __ATOMIC_ACQUIRE);
        }
        __atomic_store_n(word, 1 - mine, __ATOMIC_RELEASE);
        cLinuxFutex::wake(word, INT_MAX, WAKE_PRIVATE);
    }
}

struct sPeer
{
    uint32* word;
    uint32 rounds;
};

void* peerRoutine(void* arg)
{
    sPeer* peer = static_cast<sPeer*>(arg);
    handoff(peer->word, 1, peer->rounds);
    return NULL;
}

// A thread that sleeps on one futex word and records its result.
struct sWaiter
{
    uint32* word;
    uint32 expected;
    cLinuxFutexTimeout timeout;
    int32 result;
    uint32 done;
};

void initWaiter(sWaiter* waiter, uint32* word)
{
    waiter->word = word;
    waiter->expected = 0;
    waiter->timeout.seconds = 10;
    waiter->timeout.nanoseconds = 0;
    waiter->result = -1;
    waiter->done = 0;
}

void* waiterRoutine(void* arg)
{
    sWaiter* waiter = static_cast<sWaiter*>(arg);
    waiter->result = cLinuxFutex::wait(waiter->word, waiter->expected, WAIT_PRIVATE,
                                  &waiter->timeout);
    __atomic_store_n(&waiter->done, 1u, __ATOMIC_RELEASE);
    return NULL;
}

class cTestLinuxFutex : public cTestObject
{
public:
    void testPingPong()
    {
        // Ten runs of 10,000 handoffs each (20,000 futex wake/wait pairs
        // per run, counting both sides).
        for (int run = 0; run < 10; run++)
        {
            uint32 word = 0;
            sPeer peer = { &word, 10000 };
            cThread thread;
            thread.execute(peerRoutine, &peer);
            handoff(&word, 0, 10000);
            thread.wait();
            // The last store is the peer's, which sets the word to 0.
            TESTS_ASSERT(word == 0);
        }
    }

    void testTimeout()
    {
        uint32 word = 0;
        cLinuxFutexTimeout timeout = { 0, 20 * 1000000 };
        uint64 start = nowNs(CLOCK_MONOTONIC);
        int32 rc = cLinuxFutex::wait(&word, 0, WAIT_PRIVATE, &timeout);
        uint64 elapsed = nowNs(CLOCK_MONOTONIC) - start;
        TESTS_ASSERT(rc == -ETIMEDOUT);
        TESTS_ASSERT(elapsed >= 19 * 1000000ull);
    }

    void testAbsoluteTimeoutInPast()
    {
        // WAIT_BITSET with an absolute CLOCK_REALTIME time one second ago
        uint32 word = 0;
        cLinuxFutexTimeout past = { (int64)nowNs(CLOCK_REALTIME) / 1000000000 - 1, 0 };
        int32 rc = cLinuxFutex::op(&word, WAIT_BITSET_REALTIME, 0, &past, 0, NULL,
                              0xffffffffu);
        TESTS_ASSERT(rc == -ETIMEDOUT);
    }

    void testWaitMismatch()
    {
        uint32 word = 0;
        TESTS_ASSERT(cLinuxFutex::wait(&word, 1, WAIT_PRIVATE, NULL) == -EAGAIN);
        TESTS_ASSERT(word == 0);
    }

    void testWakeWithoutWaiters()
    {
        uint32 word = 0;
        TESTS_ASSERT(cLinuxFutex::wake(&word, INT_MAX, WAKE_PRIVATE) == 0);
    }

    void testRequeueNoWaiters()
    {
        uint32 a = 0;
        uint32 b = 0;
        // A mismatching compare value fails and changes nothing.
        TESTS_ASSERT(cLinuxFutex::op(&a, CMP_REQUEUE_PRIVATE, 1, NULL, 1, &b, 5)
                     == -EAGAIN);
        // A matching value with no waiters wakes and moves nobody.
        TESTS_ASSERT(cLinuxFutex::op(&a, CMP_REQUEUE_PRIVATE, 1, NULL, 1, &b, 0)
                     == 0);
        TESTS_ASSERT(a == 0 && b == 0);
    }

    void testWakeOpArithmetic()
    {
        // No waiters: the second word is updated by the op, nobody is woken.
        uint32 a = 0;
        uint32 b = 3;
        // b = b + 4 (ADD=1), and wake only if the old b equals 3 (EQ).
        uint32 add = encodeWakeOp(1, FX_CMP_EQ, 4, 3);
        TESTS_ASSERT(cLinuxFutex::op(&a, WAKE_OP_PRIVATE, 0, NULL, 1, &b, add) == 0);
        TESTS_ASSERT(b == 7);
        // The compare fails (old b is 7, not 99) and the op still runs.
        uint32 set = encodeWakeOp(FX_OP_SET, FX_CMP_EQ, 11, 99);
        TESTS_ASSERT(cLinuxFutex::op(&a, WAKE_OP_PRIVATE, 0, NULL, 1, &b, set) == 0);
        TESTS_ASSERT(b == 11);
    }

    void testWakeOpWakesWaiter()
    {
        uint32 w1 = 0;
        uint32 w2 = 0;
        sWaiter waiter;
        initWaiter(&waiter, &w2);
        cThread thread;
        thread.execute(waiterRoutine, &waiter);

        // SET 0 with EQ 0: the old value 0 matches, so one waiter on w2 is
        // woken, and w2 keeps the value 0 that the waiter expects. The loop
        // repeats until the waiter is asleep.
        uint32 kick = encodeWakeOp(FX_OP_SET, FX_CMP_EQ, 0, 0);
        int32 woken = 0;
        for (int i = 0; i < 5000 && woken == 0; i++)
        {
            woken = cLinuxFutex::op(&w1, WAKE_OP_PRIVATE, 0, NULL, 1, &w2, kick);
            if (woken == 0)
            {
                cOS::sleepMillisecond(1);
            }
        }
        thread.wait();
        TESTS_ASSERT(woken == 1);
        TESTS_ASSERT(waiter.result == 0);
        TESTS_ASSERT(w2 == 0);
    }

    void testCmpRequeue()
    {
        uint32 a = 0;
        uint32 b = 0;
        sWaiter first;
        sWaiter second;
        initWaiter(&first, &a);
        initWaiter(&second, &a);
        cThread threadFirst;
        cThread threadSecond;
        threadFirst.execute(waiterRoutine, &first);
        threadSecond.execute(waiterRoutine, &second);

        // Wake one waiter on a and requeue up to one to b. The kernel returns
        // the woken count plus the requeued count, so the result is 1 when
        // only one waiter was asleep and 2 when both were. The call is
        // repeated until it reports a waiter. A waiter that has not slept yet
        // stays on a and is woken by the loop below.
        int32 woken = 0;
        for (int i = 0; i < 5000 && woken == 0; i++)
        {
            woken = cLinuxFutex::op(&a, CMP_REQUEUE_PRIVATE, 1, NULL, 1, &b, 0);
            if (woken == 0)
            {
                cOS::sleepMillisecond(1);
            }
        }
        TESTS_ASSERT(woken == 1 || woken == 2);
        if (woken == 2)
        {
            // Both were asleep, so one waiter was requeued to b and is queued
            // there now. Only a wake on b can find it: exactly one.
            TESTS_ASSERT(cLinuxFutex::wake(&b, INT_MAX, WAKE_PRIVATE) == 1);
        }
        // Keep waking both words until both waiters have returned.
        for (int i = 0; i < 5000; i++)
        {
            if (__atomic_load_n(&first.done, __ATOMIC_ACQUIRE) &&
                __atomic_load_n(&second.done, __ATOMIC_ACQUIRE))
            {
                break;
            }
            cLinuxFutex::wake(&a, 1, WAKE_PRIVATE);
            cLinuxFutex::wake(&b, 1, WAKE_PRIVATE);
            cOS::sleepMillisecond(1);
        }
        threadFirst.wait();
        threadSecond.wait();
        TESTS_ASSERT(first.result == 0);
        TESTS_ASSERT(second.result == 0);
    }

    virtual void test()
    {
        testPingPong();
        testTimeout();
        testAbsoluteTimeoutInPast();
        testWaitMismatch();
        testWakeWithoutWaiters();
        testRequeueNoWaiters();
        testWakeOpArithmetic();
        testWakeOpWakesWaiter();
        testCmpRequeue();
    }

    virtual cString getName() { return __FILE__; }
};

cTestLinuxFutex g_testLinuxFutex;

} // namespace

#endif // __linux__
