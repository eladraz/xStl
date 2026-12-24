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
#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/futex.h"
#include "xStl/os/mutex.h"
#include "xStl/os/lock.h"
#include "xStl/os/thread.h"
#include "tests.h"

namespace {

const int64 SECOND_NS = 1000000000;

// The word is read and written under the mutex. The futex call only sleeps
// while the word still has the value the reader saw, so no wake-up is lost.
struct sGate
{
    cMutex mutex;
    volatile uint32 word;
    volatile uint32 started;
};

uint32 readWord(sGate* gate)
{
    cLock lock(gate->mutex);
    return gate->word;
}

uint32 readStarted(sGate* gate)
{
    cLock lock(gate->mutex);
    return gate->started;
}

void writeWord(sGate* gate, uint32 value)
{
    cLock lock(gate->mutex);
    gate->word = value;
}

// Ping-pong: the thread whose id equals 'mine' may advance the shared word.
// Each round sets the other id and wakes the peer.
void handoff(sGate* gate, uint32 mine, uint32 rounds)
{
    for (uint32 i = 0; i < rounds; i++)
    {
        uint32 seen = readWord(gate);
        while (seen != mine)
        {
            cFutex::wait(&gate->word, seen, -1);
            seen = readWord(gate);
        }
        writeWord(gate, 1 - mine);
        cFutex::wakeAll(&gate->word);
    }
}

struct sPeer
{
    sGate* gate;
    uint32 rounds;
};

void* peerRoutine(void* arg)
{
    sPeer* peer = static_cast<sPeer*>(arg);
    handoff(peer->gate, 1, peer->rounds);
    return NULL;
}

// A thread that sleeps on the gate word and records its result.
struct sWaiter
{
    sGate* gate;
    int64 timeoutNs;
    cFutex::WaitResult result;
};

void* waiterRoutine(void* arg)
{
    sWaiter* waiter = static_cast<sWaiter*>(arg);
    {
        cLock lock(waiter->gate->mutex);
        waiter->gate->started++;
    }
    waiter->result = cFutex::wait(&waiter->gate->word, 0, waiter->timeoutNs);
    return NULL;
}

class cTestFutex : public cTestObject
{
public:
    void testPingPong()
    {
        // Ten runs of 10,000 handoffs each, between two threads.
        for (int run = 0; run < 10; run++)
        {
            sGate gate;
            gate.word = 0;
            gate.started = 0;
            sPeer peer = { &gate, 10000 };
            cThread thread;
            thread.execute(peerRoutine, &peer);
            handoff(&gate, 0, 10000);
            thread.wait();
            // The last store is the peer's, which sets the word to 0.
            TESTS_ASSERT(gate.word == 0);
        }
    }

    void testTimeout()
    {
        // The elapsed time is measured with the high resolution counter, while
        // the kernel timeout is counted in clock ticks (about 16 ms on
        // Windows). A wait may therefore end about one tick early by this
        // measure, so the lower bound leaves a wide margin below the request.
        volatile uint32 word = 0;
        uint64 start = cOS::getMonotonicNanoseconds();
        cFutex::WaitResult result = cFutex::wait(&word, 0, 100 * 1000000);
        uint64 elapsed = cOS::getMonotonicNanoseconds() - start;
        TESTS_ASSERT(result == cFutex::RESULT_TIMEOUT);
        TESTS_ASSERT(elapsed >= 50 * 1000000ull);
    }

    void testZeroTimeout()
    {
        volatile uint32 word = 0;
        TESTS_ASSERT(cFutex::wait(&word, 0, 0) == cFutex::RESULT_TIMEOUT);
    }

    void testMismatchReturnsAtOnce()
    {
        // The value is 0, so a wait for 1 must not sleep. The timeout is only
        // a guard against a hang: it is 5 seconds.
        volatile uint32 word = 0;
        uint64 start = cOS::getMonotonicNanoseconds();
        TESTS_ASSERT(cFutex::wait(&word, 1, 5 * SECOND_NS) == cFutex::RESULT_OK);
        TESTS_ASSERT(cOS::getMonotonicNanoseconds() - start < 2 * 1000000000ull);
        TESTS_ASSERT(word == 0);
    }

    void testWakeWithoutWaiters()
    {
        volatile uint32 word = 0;
        cFutex::wakeOne(&word);
        cFutex::wakeAll(&word);
        TESTS_ASSERT(word == 0);
    }

    void testWakeAllReleasesWaiters()
    {
        // Three waiters sleep on the word with a 10 second guard timeout. Once
        // all of them are counted, the word changes and one wakeAll releases
        // them. None may report a timeout.
        const int waiters = 3;
        sGate gate;
        gate.word = 0;
        gate.started = 0;
        sWaiter info[waiters];
        cThread threads[waiters];
        for (int i = 0; i < waiters; i++)
        {
            info[i].gate = &gate;
            info[i].timeoutNs = 10 * SECOND_NS;
            info[i].result = cFutex::RESULT_TIMEOUT;
            threads[i].execute(waiterRoutine, &info[i]);
        }
        for (int i = 0; i < 5000 && readStarted(&gate) != (uint32)waiters; i++)
        {
            cOS::sleepMillisecond(1);
        }
        // Give the waiters time to go to sleep before the wake-up.
        cOS::sleepMillisecond(10);
        writeWord(&gate, 1);
        cFutex::wakeAll(&gate.word);
        for (int i = 0; i < waiters; i++)
        {
            threads[i].wait();
            TESTS_ASSERT(info[i].result == cFutex::RESULT_OK);
        }
    }

    virtual void test()
    {
        testPingPong();
        testTimeout();
        testZeroTimeout();
        testMismatchReturnsAtOnce();
        testWakeWithoutWaiters();
        testWakeAllReleasesWaiters();
    }

    virtual cString getName() { return __FILE__; }
};

cTestFutex g_testFutex;

} // namespace
