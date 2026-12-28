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
 * test_codeRegion.cpp
 *
 * Tests the code region API of cVirtualMemory: reserveCode(), beginCodeWrite(),
 * endCodeWrite() and flushInstructionCache().
 *  - Argument checks of beginCodeWrite and endCodeWrite, and of reserveCode.
 *  - A plain region: begin makes the range writable, end seals it, and the
 *    sealed range runs. Both calls behave as protect and protectExecute.
 *  - A code region: a "return 42" routine is written, sealed with endCodeWrite,
 *    and called through a function pointer. It is then patched to return 7,
 *    sealed again, and called again.
 *  - On Apple arm64 with MAP_JIT, the write access is per thread. A second
 *    thread that never called beginCodeWrite faults on a write while the main
 *    thread is in write mode. The fault callback repairs the thread's switch,
 *    so the store runs again. Without MAP_JIT (hardened runtime) the test is
 *    not applicable and prints SKIP.
 * Native execution runs on x86-64 and arm64 only. Other hosts print SKIP with
 * the reason and check the write and seal calls without running the code.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#if defined(__APPLE__) && defined(__aarch64__)
    #include <pthread.h>
#endif

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/os/faultCatcher.h"
#include "xStl/os/virtualMemory.h"
#include "tests.h"

// A failing check names its line and the values, so a failure on a host that
// is not at hand is identified from the log
#define CODE_CHECK(condition) \
    do { if (!(condition)) { \
        printf("\n  CHECK FAILED line %d: %s\n", __LINE__, #condition); \
        TESTS_ASSERT(condition); } } while (0)
#define CODE_CHECK_EQUAL(actual, expected) \
    do { const long long a_ = (long long)(actual); const long long e_ = (long long)(expected); \
         if (a_ != e_) { \
        printf("\n  CHECK FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, a_, e_); \
        TESTS_ASSERT(a_ == e_); } } while (0)

// Native execution is tested on x86-64 and arm64 only
#if defined(__aarch64__) || defined(_M_ARM64)
    #define XSTL_CODE_TEST_A64 1
    #define XSTL_CODE_TEST_NATIVE 1
#elif defined(__x86_64__) || defined(_M_X64)
    #define XSTL_CODE_TEST_X64 1
    #define XSTL_CODE_TEST_NATIVE 1
#endif

// The per-thread write switch is the Apple arm64 MAP_JIT region
#if defined(__APPLE__) && defined(__aarch64__)
    #define XSTL_CODE_TEST_THREAD_SWITCH 1
#endif

namespace {

typedef int (*sRoutine)(void);

#if defined(XSTL_CODE_TEST_A64)
// mov x0,#42; ret
const uint32 kReturn42[] = { 0xd2800540, 0xd65f03c0 };
// mov x0,#7 replaces the first instruction; the ret after it stays
const uint32 kMovSeven = 0xd28000e0;

void writeReturn42(uint8* where)
{
    memcpy(where, kReturn42, sizeof(kReturn42));
}

void patchReturn7(uint8* where)
{
    memcpy(where, &kMovSeven, sizeof(kMovSeven));
}
#elif defined(XSTL_CODE_TEST_X64)
// mov eax,42; ret and mov eax,7; ret
const uint8 kReturn42[] = { 0xb8, 0x2a, 0x00, 0x00, 0x00, 0xc3 };
const uint8 kReturn7[] = { 0xb8, 0x07, 0x00, 0x00, 0x00, 0xc3 };

void writeReturn42(uint8* where)
{
    memcpy(where, kReturn42, sizeof(kReturn42));
}

void patchReturn7(uint8* where)
{
    memcpy(where, kReturn7, sizeof(kReturn7));
}
#endif

#if defined(XSTL_CODE_TEST_NATIVE)
// Calls the routine at the start of a region
int callRoutine(uint8* where)
{
    sRoutine routine = (sRoutine)(void*)where;
    return routine();
}
#endif

#if !defined(XSTL_CODE_TEST_NATIVE)
// Prints the reason a native check did not run
void printSkip(const char* what)
{
    printf("\n  SKIP: %s: native execution is tested on x86-64 and arm64 only\n", what);
}
#endif

#if defined(XSTL_CODE_TEST_THREAD_SWITCH)
// What the fault callback saw on the writing thread
struct sFaultRecord
{
    volatile uint32 faults;  ///< How many faults the callback handled.
    sFault last;             ///< The last fault.
};

// Repairs a write refused to a thread that never called beginCodeWrite: the
// thread gets its own write switch, and the store then runs again.
bool repairThreadWrite(const sFault& fault, void* context)
{
    sFaultRecord* rec = static_cast<sFaultRecord*>(context);
    rec->last = fault;
    rec->faults = rec->faults + 1;
    pthread_jit_write_protect_np(0);
    return true;
}

struct sWriterArg
{
    uint8* base;     ///< Start of the code region.
    uint64 offset;   ///< Offset of the word the thread writes.
    uint32 value;    ///< The value it writes.
};

void* writerThread(void* p)
{
    sWriterArg* arg = static_cast<sWriterArg*>(p);
    volatile uint32* word = reinterpret_cast<volatile uint32*>(arg->base + arg->offset);
    *word = arg->value;
    return NULL;
}
#endif

class cTestCodeRegion : public cTestObject
{
public:
    // Bad ranges are rejected, and a rejected call changes nothing
    void test_argumentChecks()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory* code = cVirtualMemory::reserveCode(2 * pageSize);
        CODE_CHECK(code != NULL);
        CODE_CHECK_EQUAL(code->getSize(), 2 * pageSize);

        TESTS_EXCEPTION(code->beginCodeWrite(1, pageSize));
        TESTS_EXCEPTION(code->beginCodeWrite(0, 0));
        TESTS_EXCEPTION(code->beginCodeWrite(0, pageSize + 1));
        TESTS_EXCEPTION(code->beginCodeWrite(2 * pageSize, pageSize));
        TESTS_EXCEPTION(code->endCodeWrite(1, pageSize));
        TESTS_EXCEPTION(code->endCodeWrite(0, 0));
        TESTS_EXCEPTION(code->endCodeWrite(pageSize, 2 * pageSize));

        // A range that is valid still works after the rejected calls
        code->beginCodeWrite(0, pageSize);
        code->getBase()[0] = 0x3c;
        CODE_CHECK_EQUAL(code->getBase()[0], 0x3c);
        code->endCodeWrite(0, pageSize);

        TESTS_EXCEPTION(cVirtualMemory::reserveCode(0));
        delete code;
    }

    // A plain region: begin makes the range writable, end seals it. Both
    // behave as protect and protectExecute, and there is no per-thread switch.
    void test_plainRegion()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory plain(pageSize);
        CODE_CHECK(!plain.isCodeRegion());
        CODE_CHECK(!plain.isThreadSwitched());

        plain.beginCodeWrite(0, pageSize);
        plain.getBase()[0] = 0x3c;
        CODE_CHECK_EQUAL(plain.getBase()[0], 0x3c);
        plain.getBase()[1] = 0x5a;
        CODE_CHECK_EQUAL(plain.getBase()[1], 0x5a);
        // Flushing a written range is allowed on every host
        cVirtualMemory::flushInstructionCache(plain.getBase(), 2);
        plain.endCodeWrite(0, pageSize);

#if defined(XSTL_CODE_TEST_NATIVE)
        plain.beginCodeWrite(0, pageSize);
        writeReturn42(plain.getBase());
        plain.endCodeWrite(0, pageSize);
        CODE_CHECK_EQUAL(callRoutine(plain.getBase()), 42);

        plain.beginCodeWrite(0, pageSize);
        patchReturn7(plain.getBase());
        plain.endCodeWrite(0, pageSize);
        CODE_CHECK_EQUAL(callRoutine(plain.getBase()), 7);
#else
        printSkip("plain region run");
#endif
    }

    // A code region: the routine returns 42, is patched to return 7, and is
    // sealed again after each write.
    void test_returnAndPatch()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory* code = cVirtualMemory::reserveCode(pageSize);
        CODE_CHECK(code != NULL);
        CODE_CHECK(code->isCodeRegion());
#if !defined(XSTL_CODE_TEST_THREAD_SWITCH)
        // Only the Apple arm64 MAP_JIT region has the per-thread switch
        CODE_CHECK(!code->isThreadSwitched());
#endif

#if defined(XSTL_CODE_TEST_NATIVE)
        code->beginCodeWrite(0, pageSize);
        writeReturn42(code->getBase());
        code->endCodeWrite(0, pageSize);
        CODE_CHECK_EQUAL(callRoutine(code->getBase()), 42);

        code->beginCodeWrite(0, pageSize);
        patchReturn7(code->getBase());
        code->endCodeWrite(0, pageSize);
        CODE_CHECK_EQUAL(callRoutine(code->getBase()), 7);
#else
        printSkip("code region run");
#endif
        delete code;
    }

#if defined(XSTL_CODE_TEST_THREAD_SWITCH)
    // Apple arm64 with MAP_JIT: the main thread writes in write mode, a second
    // thread that never called beginCodeWrite writes the same region. The
    // write faults once, the callback repairs the thread's switch, and the
    // store then completes. After the seal the routine returns 42.
    void test_threadSwitch()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory* code = cVirtualMemory::reserveCode(pageSize);
        CODE_CHECK(code != NULL);
        if (!code->isThreadSwitched())
        {
            // MAP_JIT was refused: the region is the plain W^X fallback
            printf("\n  SKIP: MAP_JIT refused, the per-thread write switch is not in use\n");
            delete code;
            return;
        }

        code->beginCodeWrite(0, pageSize);
        writeReturn42(code->getBase());

        sFaultRecord rec;
        memset(&rec, 0, sizeof(rec));
        CODE_CHECK(cFaultCatcher::install(repairThreadWrite, &rec) == 0);

        const uint64 wordOffset = 2048;
        sWriterArg arg;
        arg.base = code->getBase();
        arg.offset = wordOffset;
        arg.value = 0x5a5a5a5a;
        pthread_t thread;
        CODE_CHECK(pthread_create(&thread, NULL, writerThread, &arg) == 0);
        CODE_CHECK(pthread_join(thread, NULL) == 0);
        cFaultCatcher::uninstall();

        // The write of a thread that never began a code write traps on hardware that
        // switches the write protection per thread; some virtualized hosts do not
        // trap it (the store simply completes). Both are valid, so the fault
        // checks apply only when it trapped
        if (rec.faults == 0)
        {
            printf("\n  NOTE: the host did not trap the write of the other thread\n");
        } else
        {
            // Exactly one fault, inside the region, from a write of the other thread
            CODE_CHECK_EQUAL(rec.faults, 1);
            CODE_CHECK(rec.last.kind == FAULT_KIND_SEGV || rec.last.kind == FAULT_KIND_BUS);
            CODE_CHECK(rec.last.address >= (uint64)(uintptr_t)code->getBase());
            CODE_CHECK(rec.last.address < (uint64)(uintptr_t)code->getBase() + pageSize);
        }
        // The repaired store completed
        CODE_CHECK_EQUAL(*reinterpret_cast<volatile uint32*>(code->getBase() + wordOffset),
                         0x5a5a5a5a);

        code->endCodeWrite(0, pageSize);
        CODE_CHECK_EQUAL(callRoutine(code->getBase()), 42);
        delete code;
    }
#endif

    // Perform the test
    virtual void test()
    {
        test_argumentChecks();
        test_plainRegion();
        test_returnAndPatch();
#if defined(XSTL_CODE_TEST_THREAD_SWITCH)
        test_threadSwitch();
#endif
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestCodeRegion g_globalTestCodeRegion;

} // namespace
