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
#include "xStl/os/mutex.h"
#include "xStl/os/lock.h"
#include "xStl/os/thread.h"
#include "xStl/os/threadLocalPointer.h"
#include "tests.h"

namespace {

// The threads count themselves in under the mutex and wait until all of them
// have arrived, so that every thread stores its value before any of them reads.
struct sGate
{
    cMutex mutex;
    uint32 arrived;  ///< Guarded by mutex.
    uint32 total;
};

uint32 arrivedCount(sGate* gate)
{
    cLock lock(gate->mutex);
    return gate->arrived;
}

void arrive(sGate* gate)
{
    cLock lock(gate->mutex);
    gate->arrived++;
}

// Waits (with a guard timeout of about 10 seconds) until every thread arrived.
void waitForAll(sGate* gate)
{
    for (int i = 0; i < 10000 && arrivedCount(gate) < gate->total; i++)
    {
        cOS::sleepMillisecond(1);
    }
}

struct sWorker
{
    cThreadLocalPointer* slot;
    sGate* gate;
    void* marker;      ///< The value this thread stores.
    void* initial;     ///< The value seen before the first set.
    void* readBack;    ///< The value seen after every thread has set its own.
    int32 setResult;
};

void* workerRoutine(void* arg)
{
    sWorker* worker = static_cast<sWorker*>(arg);
    worker->initial = worker->slot->get();
    worker->setResult = worker->slot->set(worker->marker);
    arrive(worker->gate);
    waitForAll(worker->gate);
    worker->readBack = worker->slot->get();
    return NULL;
}

// Runs 'count' workers on one slot, all started after the caller stored its
// own value, and waits for them.
void runWorkers(cThreadLocalPointer* slot, sWorker* workers, sGate* gate,
                int count)
{
    cThread threads[4];
    gate->arrived = 0;
    gate->total = count;
    for (int i = 0; i < count; i++)
    {
        workers[i].slot = slot;
        workers[i].gate = gate;
        threads[i].execute(workerRoutine, &workers[i]);
    }
    for (int i = 0; i < count; i++)
    {
        threads[i].wait();
    }
}

class cTestThreadLocal : public cTestObject
{
public:
    void testTwoThreadsSeeOwnValues()
    {
        // Each thread stores a different marker and reads it back after the
        // other thread has stored its own: a shared slot would show the other
        // marker. The main thread keeps its own value throughout.
        static char markerA;
        static char markerB;
        static char markerMain;
        cThreadLocalPointer slot;
        sGate gate;
        sWorker workers[2];
        workers[0].marker = &markerA;
        workers[1].marker = &markerB;
        TESTS_ASSERT(slot.set(&markerMain) == 0);
        runWorkers(&slot, workers, &gate, 2);
        for (int i = 0; i < 2; i++)
        {
            TESTS_ASSERT(workers[i].setResult == 0);
            TESTS_ASSERT(workers[i].readBack == workers[i].marker);
        }
        TESTS_ASSERT(workers[0].readBack != workers[1].readBack);
        TESTS_ASSERT(slot.get() == &markerMain);
    }

    void testNewThreadSeesNull()
    {
        // The main thread has a value, but a new thread starts with NULL.
        static char marker;
        cThreadLocalPointer slot;
        sGate gate;
        sWorker worker;
        worker.marker = &marker;
        TESTS_ASSERT(slot.set(&marker) == 0);
        runWorkers(&slot, &worker, &gate, 1);
        TESTS_ASSERT(worker.initial == NULL);
        TESTS_ASSERT(worker.readBack == &marker);
        TESTS_ASSERT(slot.get() == &marker);
    }

    void testSetNullClears()
    {
        static char marker;
        cThreadLocalPointer slot;
        TESTS_ASSERT(slot.get() == NULL);
        TESTS_ASSERT(slot.set(&marker) == 0);
        TESTS_ASSERT(slot.get() == &marker);
        TESTS_ASSERT(slot.set(NULL) == 0);
        TESTS_ASSERT(slot.get() == NULL);
    }

    void testObjectsAreIndependent()
    {
        static char markerFirst;
        static char markerSecond;
        cThreadLocalPointer first;
        cThreadLocalPointer second;
        TESTS_ASSERT(first.set(&markerFirst) == 0);
        TESTS_ASSERT(second.get() == NULL);
        TESTS_ASSERT(second.set(&markerSecond) == 0);
        TESTS_ASSERT(first.get() == &markerFirst);
        TESTS_ASSERT(second.get() == &markerSecond);
        TESTS_ASSERT(first.set(NULL) == 0);
        TESTS_ASSERT(first.get() == NULL);
        TESTS_ASSERT(second.get() == &markerSecond);
    }

    void testCreateAndDestroyRepeatedly()
    {
        // Keys are deleted by the destructor, so creating many objects does
        // not run out of keys (or TLS indexes).
        static char marker;
        for (int i = 0; i < 1000; i++)
        {
            cThreadLocalPointer slot;
            TESTS_ASSERT(slot.get() == NULL);
            TESTS_ASSERT(slot.set(&marker) == 0);
        }
    }

    virtual void test()
    {
        testTwoThreadsSeeOwnValues();
        testNewThreadSeesNull();
        testSetNullClears();
        testObjectsAreIndependent();
        testCreateAndDestroyRepeatedly();
    }

    virtual cString getName() { return __FILE__; }
};

cTestThreadLocal g_testThreadLocal;

} // namespace
