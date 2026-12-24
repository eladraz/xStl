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
 * test_faultCatcher.cpp
 *
 * Tests cFaultCatcher on Unix (Linux and macOS): the install return values,
 * replacement of the callback, the restoring uninstall, the signal number
 * and the program counter of a synthetic signal, and a real fault that the
 * callback repairs so that the store retries, two such faults on two pages
 * (which needs the handler to re-arm itself), and the kind of each fault. The
 * fault's program counter is checked against the function that holds the
 * store. A callback that returns false ends the process, so that path would
 * need a child process and is not tested here. Windows has no test here.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come before xStl/types.h, which defines the 'uint' macro. The
// POSIX headers do not exist on Windows (_WIN32 is defined before any header).
#if !defined(_WIN32)
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#endif

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/os/posixProcess.h"
#include "xStl/os/virtualMemory.h"
#include "tests.h"

#if defined(XSTL_LINUX)

#include "xStl/os/faultCatcher.h"

namespace {

// What a test callback saw. The handler writes it on the faulting thread.
struct sRecord
{
    volatile uint32 calls;  ///< How many times the callback ran.
    sFault last;            ///< The fault of the last call.
    cVirtualMemory* mem;    ///< The region whose page is repaired (restorePage only).
};

// Records the fault and returns true, so that a synthetic signal goes on to
// the next instruction instead of ending the process.
bool recordFault(const sFault& fault, void* context)
{
    sRecord* rec = static_cast<sRecord*>(context);
    rec->last = fault;
    rec->calls = rec->calls + 1;
    return true;
}

// Makes the page of the fault writable and returns true, so that the store
// retries and succeeds.
bool restorePage(const sFault& fault, void* context)
{
    sRecord* rec = static_cast<sRecord*>(context);
    rec->last = fault;
    rec->calls = rec->calls + 1;
    const uint64 pageSize = cVirtualMemory::getPageSize();
    const uint64 offset = (fault.address - (uint64)(uintptr_t)rec->mem->getBase())
                          & ~(pageSize - 1);
    rec->mem->protect(offset, pageSize, true, true);
    return true;
}

// The store that faults. It must stay a separate function: the test checks
// that the program counter lies inside it.
__attribute__((noinline)) void storeByte(volatile uint8* p)
{
    *p = 0x5A;
}

// Sends a signal to the calling thread and waits for its delivery.
int32 signalSelf(int32 signo)
{
    int rc = pthread_kill(pthread_self(), signo);
    return (rc == 0) ? 0 : -rc;
}

// The disposition the process has for a signal.
void readDisposition(int32 signo, struct sigaction* out)
{
    memset(out, 0, sizeof(*out));
    sigaction(signo, NULL, out);
}

class cTestFaultCatcher : public cTestObject
{
public:
    // install returns 0 and rejects a NULL callback; installOnThisThread is idempotent.
    void test_installReturns()
    {
        sRecord rec;
        memset(&rec, 0, sizeof(rec));
        TESTS_ASSERT(cFaultCatcher::install(NULL, &rec) == -EINVAL);
        TESTS_ASSERT(cFaultCatcher::install(recordFault, &rec) == 0);
        TESTS_ASSERT(cFaultCatcher::installOnThisThread() == 0);
        TESTS_ASSERT(cFaultCatcher::installOnThisThread() == 0);
        cFaultCatcher::uninstall();
        cFaultCatcher::uninstall();
    }

    // A second install replaces the callback: only the new one runs.
    void test_replacement()
    {
        sRecord first, second;
        memset(&first, 0, sizeof(first));
        memset(&second, 0, sizeof(second));
        TESTS_ASSERT(cFaultCatcher::install(recordFault, &first) == 0);
        TESTS_ASSERT(cFaultCatcher::install(recordFault, &second) == 0);
        TESTS_ASSERT(signalSelf(SIGBUS) == 0);
        TESTS_ASSERT(second.calls == 1);
        TESTS_ASSERT(second.last.kind == FAULT_KIND_BUS);
        TESTS_ASSERT(first.calls == 0);
        cFaultCatcher::uninstall();
    }

    // A synthetic signal reports its number and a program counter. It is not a
    // memory fault, so the address is 0 and the code is not a hardware code.
    void test_syntheticSignal()
    {
        sRecord rec;
        memset(&rec, 0, sizeof(rec));
        TESTS_ASSERT(cFaultCatcher::install(recordFault, &rec) == 0);
        TESTS_ASSERT(signalSelf(SIGFPE) == 0);
        TESTS_ASSERT(rec.calls == 1);
        TESTS_ASSERT(rec.last.signo == SIGFPE);
        TESTS_ASSERT(rec.last.kind == FAULT_KIND_FPE);
        TESTS_ASSERT(rec.last.pc != 0);
        TESTS_ASSERT(rec.last.address == 0);
        // Sent by a program: Linux codes are <= 0, Darwin codes are 0x10000 and above
        TESTS_ASSERT((int32)rec.last.code <= 0 || rec.last.code >= 0x10000);
        cFaultCatcher::uninstall();
    }

    // uninstall restores the disposition from before install, so the
    // callback no longer runs.
    void test_uninstallRestores()
    {
        TESTS_ASSERT(cPosixProcess::setDisposition(SIGILL, cPosixProcess::DISPOSITION_IGNORE) == 0);
        struct sigaction current;
        readDisposition(SIGILL, &current);
        TESTS_ASSERT(current.sa_handler == SIG_IGN);

        sRecord rec;
        memset(&rec, 0, sizeof(rec));
        TESTS_ASSERT(cFaultCatcher::install(recordFault, &rec) == 0);
        readDisposition(SIGILL, &current);
        TESTS_ASSERT(current.sa_handler != SIG_IGN);
        TESTS_ASSERT(current.sa_handler != SIG_DFL);

        cFaultCatcher::uninstall();
        readDisposition(SIGILL, &current);
        TESTS_ASSERT(current.sa_handler == SIG_IGN);
        TESTS_ASSERT(signalSelf(SIGILL) == 0);
        TESTS_ASSERT(rec.calls == 0);

        TESTS_ASSERT(cPosixProcess::setDisposition(SIGILL, cPosixProcess::DISPOSITION_DEFAULT) == 0);
    }

    // A real fault: a store to a page with no access. The callback makes the
    // page writable and returns, so the store retries and succeeds. The
    // program counter must lie in storeByte, and the address must be the page.
    void test_faultProgramCounter()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(2 * pageSize);
        mem.protectNoAccess(0, pageSize);

        sRecord rec;
        memset(&rec, 0, sizeof(rec));
        rec.mem = &mem;
        TESTS_ASSERT(cFaultCatcher::install(restorePage, &rec) == 0);
        storeByte(mem.getBase());
        cFaultCatcher::uninstall();

        TESTS_ASSERT(rec.calls == 1);
        // A page without access is SIGSEGV on Linux; macOS reports a protection
        // failure on a mapped page as SIGBUS
        TESTS_ASSERT(rec.last.signo == SIGSEGV || rec.last.signo == SIGBUS);
        TESTS_ASSERT(rec.last.kind == ((rec.last.signo == SIGSEGV) ? FAULT_KIND_SEGV : FAULT_KIND_BUS));
        TESTS_ASSERT(rec.last.address == (uint64)(uintptr_t)mem.getBase());
        const uint64 start = (uint64)reinterpret_cast<uintptr_t>(&storeByte);
        TESTS_ASSERT(rec.last.pc >= start);
        TESTS_ASSERT(rec.last.pc < start + 256);
        TESTS_ASSERT(*mem.getBase() == 0x5A);
    }

    // Two faults on two pages, each repaired by a callback that returns true.
    // The second fault is caught only because the handler re-armed itself
    // after the first one; without that, the process would end here.
    void test_repairedFaultsRearm()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(3 * pageSize);
        mem.protectNoAccess(0, 2 * pageSize);

        sRecord rec;
        memset(&rec, 0, sizeof(rec));
        rec.mem = &mem;
        TESTS_ASSERT(cFaultCatcher::install(restorePage, &rec) == 0);
        storeByte(mem.getBase());
        storeByte(mem.getBase() + pageSize);
        cFaultCatcher::uninstall();

        TESTS_ASSERT(rec.calls == 2);
        TESTS_ASSERT(rec.last.kind == FAULT_KIND_SEGV || rec.last.kind == FAULT_KIND_BUS);
        TESTS_ASSERT(rec.last.address == (uint64)(uintptr_t)(mem.getBase() + pageSize));
        TESTS_ASSERT(mem.getBase()[0] == 0x5A);
        TESTS_ASSERT(mem.getBase()[pageSize] == 0x5A);
    }

    virtual void test()
    {
        test_installReturns();
        test_replacement();
        test_syntheticSignal();
        test_uninstallRestores();
        test_faultProgramCounter();
        test_repairedFaultsRearm();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestFaultCatcher g_globalTestFaultCatcher;

} // namespace

#else

class cTestFaultCatcher : public cTestObject {
public:
    // No fault catcher is tested on this platform
    virtual void test() {}
    virtual cString getName() { return __FILE__; }
};

cTestFaultCatcher g_globalTestFaultCatcher;

#endif
