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
 * test_processSignals.cpp
 *
 * Tests cProcessSignals. On Unix: a SIGTERM sets the TERMINATE bit, a poller wait in
 * another thread ends when SIGINT arrives, a second catchRequests() replaces the
 * first, releaseRequests() restores the default dispositions, a bad word throws, and
 * ignoreBrokenPipe() ignores SIGPIPE. On Windows: the registration succeeds, and a
 * console Ctrl+Break sets the INTERRUPT bit (skipped when the process has no console).
 *
 * Author: Elad Raz <e@eladraz.com>
 */

#if defined(_WIN32)
// types.h includes winsock2.h before windows.h (the tests project has no precompiled header)
#include "xStl/types.h"
#endif

// System headers come before xStl/types.h, which defines the 'uint' macro.
#if !defined(_WIN32)
#include <signal.h>
#include <string.h>
#include <stdint.h>
#include "xStl/os/posixProcess.h"
#else
#include <stdio.h>
#include <windows.h>
#endif

#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/atomic.h"
#include "xStl/os/thread.h"
#include "xStl/os/poller.h"
#include "xStl/os/processSignals.h"
#include "xStl/except/exception.h"
#include "tests.h"

#if defined(XSTL_LINUX)

namespace {

// Waits up to about 10 s until the bits are set in the word. Returns true when they are.
bool waitBits(volatile uint32* word, uint32 bits)
{
    for (int i = 0; i < 10000; i++)
    {
        if ((cAtomic::load(word) & bits) == bits)
        {
            return true;
        }
        cOS::sleepMillisecond(1);
    }
    return false;
}

// The disposition the host has for a signal (sigaction).
bool hostIs(int signo, void (*handler)(int))
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    sigaction(signo, NULL, &action);
    return action.sa_handler == handler;
}

struct sWaitRecord
{
    cPoller* poller;
    cPoller::WaitStatus status;
    uint64 elapsedNs;
};

void* waitRoutine(void* argument)
{
    sWaitRecord* record = (sWaitRecord*)argument;
    cArray<cPollerReady> ready;
    uint64 start = cOS::getMonotonicNanoseconds();
    record->status = record->poller->wait(5000, ready);
    record->elapsedNs = cOS::getMonotonicNanoseconds() - start;
    return NULL;
}

class cTestProcessSignals : public cTestObject {
public:
    // SIGTERM sets the TERMINATE bit only; SIGINT sets the INTERRUPT bit only.
    void test_requestBits()
    {
        volatile uint32 pending = 0;
        cProcessSignals::catchRequests(&pending, cProcessSignals::REQUEST_INTERRUPT | cProcessSignals::REQUEST_TERMINATE);

        cPosixProcess::kill(cPosixProcess::getPid(), SIGTERM);
        TESTS_ASSERT(waitBits(&pending, cProcessSignals::REQUEST_TERMINATE));
        TESTS_ASSERT((pending & cProcessSignals::REQUEST_INTERRUPT) == 0);

        cAtomic::store(&pending, 0u);
        cPosixProcess::kill(cPosixProcess::getPid(), SIGINT);
        TESTS_ASSERT(waitBits(&pending, cProcessSignals::REQUEST_INTERRUPT));
        TESTS_ASSERT((pending & cProcessSignals::REQUEST_TERMINATE) == 0);

        cProcessSignals::releaseRequests();
    }

    // A wait in another thread ends with RESULT_WOKEN or RESULT_INTERRUPTED when SIGINT arrives.
    void test_pollerWokenBySignal()
    {
        volatile uint32 pending = 0;
        cPoller poller;
        cProcessSignals::catchRequests(&pending, cProcessSignals::REQUEST_INTERRUPT, &poller);

        sWaitRecord record;
        record.poller = &poller;
        record.status = cPoller::RESULT_TIMEOUT;
        record.elapsedNs = 0;
        cThread worker;
        worker.execute((ThreadRoutine)waitRoutine, &record);
        cOS::sleepMillisecond(100);
        cPosixProcess::kill(cPosixProcess::getPid(), SIGINT);
        worker.wait();

        TESTS_ASSERT(record.status == cPoller::RESULT_WOKEN || record.status == cPoller::RESULT_INTERRUPTED);
        TESTS_ASSERT(record.elapsedNs < 4000ULL * 1000000ULL);
        TESTS_ASSERT(waitBits(&pending, cProcessSignals::REQUEST_INTERRUPT));

        cProcessSignals::releaseRequests();
    }

    // releaseRequests() puts SIG_DFL back on the signals that were caught.
    void test_releaseRestoresDefault()
    {
        volatile uint32 pending = 0;
        cProcessSignals::catchRequests(&pending, cProcessSignals::REQUEST_TERMINATE | cProcessSignals::REQUEST_HANGUP);
        TESTS_ASSERT(!hostIs(SIGTERM, SIG_DFL));
        TESTS_ASSERT(!hostIs(SIGHUP, SIG_DFL));

        cProcessSignals::releaseRequests();
        TESTS_ASSERT(hostIs(SIGTERM, SIG_DFL));
        TESTS_ASSERT(hostIs(SIGHUP, SIG_DFL));
        TESTS_ASSERT(hostIs(SIGINT, SIG_DFL));
    }

    // A second catchRequests() replaces the first: the old signal goes back to its default.
    void test_secondCallReplaces()
    {
        volatile uint32 first = 0;
        volatile uint32 second = 0;
        cProcessSignals::catchRequests(&first, cProcessSignals::REQUEST_INTERRUPT);
        TESTS_ASSERT(!hostIs(SIGINT, SIG_DFL));

        cProcessSignals::catchRequests(&second, cProcessSignals::REQUEST_TERMINATE);
        TESTS_ASSERT(hostIs(SIGINT, SIG_DFL));
        TESTS_ASSERT(!hostIs(SIGTERM, SIG_DFL));

        cPosixProcess::kill(cPosixProcess::getPid(), SIGTERM);
        TESTS_ASSERT(waitBits(&second, cProcessSignals::REQUEST_TERMINATE));
        TESTS_ASSERT(first == 0);

        cProcessSignals::releaseRequests();
    }

    // A word that is NULL or misaligned is refused with an exception.
    void test_badWordThrows()
    {
        bool thrown = false;
        try {
            cProcessSignals::catchRequests(NULL, cProcessSignals::REQUEST_INTERRUPT);
        } catch (cException&) {
            thrown = true;
        }
        TESTS_ASSERT(thrown);
        TESTS_ASSERT(hostIs(SIGINT, SIG_DFL));
    }

    // ignoreBrokenPipe() ignores SIGPIPE; the old disposition is restored afterwards.
    void test_ignoreBrokenPipe()
    {
        bool wasIgnored = hostIs(SIGPIPE, SIG_IGN);
        cProcessSignals::ignoreBrokenPipe();
        TESTS_ASSERT(hostIs(SIGPIPE, SIG_IGN));
        if (!wasIgnored)
        {
            TESTS_ASSERT(cPosixProcess::setDisposition(SIGPIPE, cPosixProcess::DISPOSITION_DEFAULT) == 0);
        }
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }

    virtual void test()
    {
        test_requestBits();
        test_pollerWokenBySignal();
        test_releaseRestoresDefault();
        test_secondCallReplaces();
        test_badWordThrows();
        test_ignoreBrokenPipe();
    }
};

// Instance test object
cTestProcessSignals g_globalTestProcessSignals;

} // namespace

#elif defined(XSTL_WINDOWS)

namespace {

class cTestProcessSignals : public cTestObject {
public:
    // Registration succeeds; a console Ctrl+Break sets the INTERRUPT bit within 2 s.
    void test_consoleBreak()
    {
        volatile uint32 pending = 0;
        cProcessSignals::catchRequests(&pending, cProcessSignals::REQUEST_INTERRUPT | cProcessSignals::REQUEST_TERMINATE);

        if (!GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, 0))
        {
            printf("test_processSignals: no console, Ctrl+Break test skipped\n");
        }
        else
        {
            bool seen = false;
            for (int i = 0; i < 2000 && !seen; i++)
            {
                seen = (cAtomic::load(&pending) & cProcessSignals::REQUEST_INTERRUPT) != 0;
                cOS::sleepMillisecond(1);
            }
            TESTS_ASSERT(seen);
        }

        cProcessSignals::releaseRequests();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }

    virtual void test()
    {
        test_consoleBreak();
    }
};

// Instance test object
cTestProcessSignals g_globalTestProcessSignals;

} // namespace

#else

class cTestProcessSignals : public cTestObject {
public:
    // No signal source on this platform; nothing to test
    virtual void test() {}
    virtual cString getName() { return __FILE__; }
};

cTestProcessSignals g_globalTestProcessSignals;

#endif
