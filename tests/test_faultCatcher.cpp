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
 * need a child process and is not tested here. The register accessors are
 * tested on x86-64, arm64 and riscv64: a callback skips a faulting load by
 * moving the program counter past it, and reads back a register planted before
 * the load.
 * On Windows (x64, ARM64 and Win32) the filter is tested: an access violation
 * is reported with its address, and a repaired fault retries the store. The
 * x64 and ARM64 tests also read and set the registers of the fault through
 * assembly probes, and run two threads that fault at the same time.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come before xStl/types.h, which defines the 'uint' macro. The
// POSIX headers do not exist on Windows (_WIN32 is defined before any header).
#include <errno.h>
#include <stdio.h>
#include <string.h>

#if !defined(_WIN32)
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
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

// The register probe. A block of uint64 holds the planted value of register n
// at index n (DWARF numbering). The probe loads every register from the block,
// faults on a protected page, and the callback skips the load and compares every
// register with the block. The block itself is the base register of the probe.
// Slots 32 and 33 keep the caller's frame pointer and link register (arm64) or
// frame pointer (x86-64), slot 34 receives the result after the fault.
// The register probe runs on the CPUs with a register layout below.
#if defined(__aarch64__) || defined(__x86_64__) || (defined(__riscv) && __riscv_xlen == 64)
#define TEST_REGISTERS 1
#endif

#define TEST_BLOCK_SIZE 40
#define TEST_RESULT_SLOT 34
#define TEST_SAVE_SLOT 32
#if defined(__aarch64__)
#define TEST_REGISTER_COUNT 32          // x0 to x30 and sp
#define TEST_SP_REGISTER 31
#define TEST_BASE_REGISTER 16           // x16 holds the block
#define TEST_FAULT_REGISTER 17          // x17 holds the protected page
#define TEST_LOAD_LENGTH 4
#elif defined(__x86_64__)
#define TEST_REGISTER_COUNT 17          // rax to r15 and rip (16)
#define TEST_SP_REGISTER 7              // rsp is not planted
#define TEST_BASE_REGISTER 15           // r15 holds the block
#define TEST_FAULT_REGISTER 1           // rdx holds the protected page
#define TEST_PC_REGISTER 16             // rip, compared with the fault's pc
#define TEST_LOAD_LENGTH 3
#elif defined(__riscv)
#define TEST_REGISTER_COUNT 32          // x0 to x31
#define TEST_SP_REGISTER 2              // sp is not planted
#define TEST_BASE_REGISTER 31           // t6 holds the block
#define TEST_FAULT_REGISTER 30          // t5 holds the protected page
#define TEST_LOAD_LENGTH 4
#endif

#if defined(TEST_REGISTERS)

// What the register callback saw. It skips the load by moving pc past it.
struct sSkipRecord
{
    volatile uint32 calls;  ///< How many times the callback ran.
    const uint64* block;    ///< The planted values.
    uint64 faultPc;         ///< fault.pc as the callback received it.
    uint64 pc;              ///< The program counter getPc read.
    uint32 mismatches;      ///< Registers that differ from the block.
    int32 rcPc;             ///< getPc's result.
    int32 rcRegisterEnd;    ///< getRegister on the first number past the CPU's last.
    int32 rcSet;            ///< setPc's result.
};

// True when the probe plants register n. The platform registers are not: x18
// on arm64 (Darwin), and gp and tp on riscv64, which the C library relies on.
bool isPlanted(uint32 n)
{
#if defined(__aarch64__)
    return n != 18;
#elif defined(__riscv)
    return n != 3 && n != 4;
#else
    (void)n;
    return true;
#endif
}

// Counts the registers of the fault that differ from the planted block. Every
// number below TEST_REGISTER_COUNT must read; the stack pointer must be non-zero,
// the program counter must equal fault.pc, and an unplanted register is not compared.
uint32 countMismatches(const sFault& fault, const uint64* block)
{
    uint32 bad = 0;
    for (uint32 n = 0; n < TEST_REGISTER_COUNT; n++)
    {
        uint64 value = 0;
        if (cFaultCatcher::getRegister(fault, n, &value) != 0)
        {
            bad++;
            continue;
        }
        if (n == TEST_SP_REGISTER)
        {
            if (value == 0)
            {
                bad++;
            }
        }
#if defined(TEST_PC_REGISTER)
        else if (n == TEST_PC_REGISTER)
        {
            if (value != fault.pc)
            {
                bad++;
            }
        }
#endif
        else if (isPlanted(n) && value != block[n])
        {
            bad++;
        }
    }
    return bad;
}

// Skips the faulting load of plantAndLoad and records what it saw. A second
// call means that the skip did not work: the callback then returns false, so
// the process ends instead of looping on the same load.
bool skipLoad(const sFault& fault, void* context)
{
    sSkipRecord* rec = static_cast<sSkipRecord*>(context);
    rec->calls = rec->calls + 1;
    if (rec->calls != 1)
    {
        return false;
    }
    rec->faultPc = fault.pc;
    rec->mismatches = countMismatches(fault, rec->block);
    rec->rcPc = cFaultCatcher::getPc(fault, &rec->pc);
    uint64 unused = 0;
    rec->rcRegisterEnd = cFaultCatcher::getRegister(fault, TEST_REGISTER_COUNT, &unused);
    rec->rcSet = cFaultCatcher::setPc(fault, fault.pc + TEST_LOAD_LENGTH);
    return rec->rcSet == 0;
}

#if defined(__aarch64__)
// Loads x0 to x30 (except x18) from the block, faults on the page in x17, and
// writes 77 to the result slot. The frame pointer and link register are saved
// in the block first and restored after the fault.
__attribute__((noinline)) void plantAndLoad(uint64* block)
{
    register uint64* base asm("x16") = block;
    asm volatile(
        "str x29, [x16, #256]\n"
        "str x30, [x16, #264]\n"
        "ldr x0, [x16, #0]\n"
        "ldr x1, [x16, #8]\n"
        "ldr x2, [x16, #16]\n"
        "ldr x3, [x16, #24]\n"
        "ldr x4, [x16, #32]\n"
        "ldr x5, [x16, #40]\n"
        "ldr x6, [x16, #48]\n"
        "ldr x7, [x16, #56]\n"
        "ldr x8, [x16, #64]\n"
        "ldr x9, [x16, #72]\n"
        "ldr x10, [x16, #80]\n"
        "ldr x11, [x16, #88]\n"
        "ldr x12, [x16, #96]\n"
        "ldr x13, [x16, #104]\n"
        "ldr x14, [x16, #112]\n"
        "ldr x15, [x16, #120]\n"
        "ldr x17, [x16, #136]\n"
        "ldr x19, [x16, #152]\n"
        "ldr x20, [x16, #160]\n"
        "ldr x21, [x16, #168]\n"
        "ldr x22, [x16, #176]\n"
        "ldr x23, [x16, #184]\n"
        "ldr x24, [x16, #192]\n"
        "ldr x25, [x16, #200]\n"
        "ldr x26, [x16, #208]\n"
        "ldr x27, [x16, #216]\n"
        "ldr x28, [x16, #224]\n"
        "ldr x29, [x16, #232]\n"
        "ldr x30, [x16, #240]\n"
        "ldr x2, [x17]\n"
        "ldr x29, [x16, #256]\n"
        "ldr x30, [x16, #264]\n"
        "mov x0, #77\n"
        "str x0, [x16, #272]\n"
        :
        : "r"(base)
        : "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11",
          "x12", "x13", "x14", "x15", "x17", "x19", "x20", "x21", "x22", "x23",
          "x24", "x25", "x26", "x27", "x28", "memory");
}
#elif defined(__riscv)
// Loads x1 and x5 to x31 from the block, except x2 to x4 (sp, gp and tp) and
// the base t6, which holds the block already. ra and s0 are saved in the block
// first and restored after the fault. The load of t5 faults on the page in t5.
__attribute__((noinline)) void plantAndLoad(uint64* block)
{
    register uint64* base asm("t6") = block;
    asm volatile(
        "sd ra, 264(t6)\n"
        "sd s0, 256(t6)\n"
        "ld ra, 8(t6)\n"
        "ld t0, 40(t6)\n"
        "ld t1, 48(t6)\n"
        "ld t2, 56(t6)\n"
        "ld s0, 64(t6)\n"
        "ld s1, 72(t6)\n"
        "ld a0, 80(t6)\n"
        "ld a1, 88(t6)\n"
        "ld a2, 96(t6)\n"
        "ld a3, 104(t6)\n"
        "ld a4, 112(t6)\n"
        "ld a5, 120(t6)\n"
        "ld a6, 128(t6)\n"
        "ld a7, 136(t6)\n"
        "ld s2, 144(t6)\n"
        "ld s3, 152(t6)\n"
        "ld s4, 160(t6)\n"
        "ld s5, 168(t6)\n"
        "ld s6, 176(t6)\n"
        "ld s7, 184(t6)\n"
        "ld s8, 192(t6)\n"
        "ld s9, 200(t6)\n"
        "ld s10, 208(t6)\n"
        "ld s11, 216(t6)\n"
        "ld t3, 224(t6)\n"
        "ld t4, 232(t6)\n"
        "ld t5, 240(t6)\n"
        "ld t0, 0(t5)\n"
        "ld ra, 264(t6)\n"
        "ld s0, 256(t6)\n"
        "li t0, 77\n"
        "sd t0, 272(t6)\n"
        :
        : "r"(base)
        : "t0", "t1", "t2", "s1", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7",
          "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "t3", "t4",
          "t5", "memory");
}
#elif defined(__x86_64__)
// Loads rax, rdx, rcx, rbx, rsi, rdi, rbp and r8 to r14 from the block, faults
// on the page in rdx, and writes 77 to the result slot. rbp is saved in the
// block first and restored after the fault.
__attribute__((noinline)) void plantAndLoad(uint64* block)
{
    register uint64* base asm("r15") = block;
    asm volatile(
        "movq %%rbp, 256(%%r15)\n"
        "movq 48(%%r15), %%rbp\n"
        "movq 0(%%r15), %%rax\n"
        "movq 8(%%r15), %%rdx\n"
        "movq 16(%%r15), %%rcx\n"
        "movq 24(%%r15), %%rbx\n"
        "movq 32(%%r15), %%rsi\n"
        "movq 40(%%r15), %%rdi\n"
        "movq 64(%%r15), %%r8\n"
        "movq 72(%%r15), %%r9\n"
        "movq 80(%%r15), %%r10\n"
        "movq 88(%%r15), %%r11\n"
        "movq 96(%%r15), %%r12\n"
        "movq 104(%%r15), %%r13\n"
        "movq 112(%%r15), %%r14\n"
        "movq (%%rdx), %%rcx\n"
        "movq 256(%%r15), %%rbp\n"
        "movq $77, 272(%%r15)\n"
        :
        : "r"(base)
        : "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11",
          "r12", "r13", "r14", "memory");
}
#endif

// Fills a block for plantAndLoad: distinct values, the block as the base
// register and the protected page as the faulting address.
void fillBlock(uint64* block, const void* page)
{
    memset(block, 0, sizeof(uint64) * TEST_BLOCK_SIZE);
    for (uint32 n = 0; n < 32; n++)
    {
        block[n] = 0x1000 + 0x10 * n;
    }
#if defined(__riscv)
    block[0] = 0;   // x0 is hardwired to zero
#endif
    block[TEST_BASE_REGISTER] = (uint64)(uintptr_t)block;
    block[TEST_FAULT_REGISTER] = (uint64)(uintptr_t)page;
}

// One thread of the concurrent test: it makes its faulting loads on its own
// protected page and checks each result.
struct sFaultThread
{
    uint32 bad;      ///< Rounds whose result was not 77.
    uint32 rounds;   ///< How many faulting loads the thread makes.
};

void* faultThread(void* arg)
{
    sFaultThread* thread = static_cast<sFaultThread*>(arg);
    const uint64 pageSize = cVirtualMemory::getPageSize();
    cVirtualMemory mem(pageSize);
    mem.protectNoAccess(0, pageSize);
    uint64 block[TEST_BLOCK_SIZE];
    for (uint32 i = 0; i < thread->rounds; i++)
    {
        fillBlock(block, mem.getBase());
        plantAndLoad(block);
        if (block[TEST_RESULT_SLOT] != 77)
        {
            thread->bad++;
        }
    }
    return NULL;
}

#endif // TEST_REGISTERS

#if defined(TEST_REGISTERS)

// What the error probe saw on a synthetic signal.
struct sProbeRecord
{
    int32 rcBadNumber;      ///< getRegister with a number the CPU does not have.
    int32 rcNullValue;      ///< getRegister with a NULL output.
    int32 rcNoContextPc;    ///< getPc on a fault without a context.
    int32 rcNoContextSet;   ///< setPc on a fault without a context.
    int32 rcNoContextReg;   ///< getRegister on a fault without a context.
    int32 rcNullPc;         ///< getPc with a NULL output.
    bool hasContext;        ///< The synthetic signal carries a context.
};

// Probes the error results of the register accessors. It returns true, so the
// synthetic signal resumes after the probe.
bool probeErrors(const sFault& fault, void* context)
{
    sProbeRecord* rec = static_cast<sProbeRecord*>(context);
    uint64 value = 0;
    rec->hasContext = fault.context != NULL;
    rec->rcBadNumber = cFaultCatcher::getRegister(fault, 99, &value);
    rec->rcNullValue = cFaultCatcher::getRegister(fault, 0, NULL);
    rec->rcNullPc = cFaultCatcher::getPc(fault, NULL);
    sFault detached = fault;
    detached.context = NULL;
    rec->rcNoContextPc = cFaultCatcher::getPc(detached, &value);
    rec->rcNoContextSet = cFaultCatcher::setPc(detached, 0);
    rec->rcNoContextReg = cFaultCatcher::getRegister(detached, 0, &value);
    return true;
}

#endif // TEST_REGISTERS

// The store that faults. It must stay a separate function: the test checks
// that the program counter lies inside it.
__attribute__((noinline)) void storeByte(volatile uint8* p)
{
    *p = 0x5A;
}

// Stores into the page that is still protected: a fault inside the callback.
bool faultInside(const sFault& fault, void* context)
{
    (void)fault;
    storeByte(static_cast<volatile uint8*>(context));
    return true;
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
    // The second fault is caught only because the handler stays installed
    // after a repaired fault; a handler that resets itself would end the process here.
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

    // Every register of the machine reads back the value planted before a
    // faulting load (the frame pointer and link register included), the
    // register past the CPU's last gives -EINVAL, and the program counter read
    // by getPc equals fault.pc. The skip then runs the code after the load.
    void test_faultRegisters()
    {
#if defined(TEST_REGISTERS)
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(2 * pageSize);
        mem.protectNoAccess(0, pageSize);
        uint64 block[TEST_BLOCK_SIZE];
        fillBlock(block, mem.getBase());

        sSkipRecord rec;
        memset(&rec, 0, sizeof(rec));
        rec.block = block;
        TESTS_ASSERT(cFaultCatcher::install(skipLoad, &rec) == 0);
        plantAndLoad(block);
        cFaultCatcher::uninstall();

        TESTS_ASSERT(rec.calls == 1);
        TESTS_ASSERT(rec.mismatches == 0);
        TESTS_ASSERT(rec.rcPc == 0);
        TESTS_ASSERT(rec.pc == rec.faultPc);
        TESTS_ASSERT(rec.rcRegisterEnd == -EINVAL);
        TESTS_ASSERT(rec.rcSet == 0);
        const uint64 start = (uint64)reinterpret_cast<uintptr_t>(&plantAndLoad);
        TESTS_ASSERT(rec.pc >= start);
        TESTS_ASSERT(rec.pc < start + 256);
        TESTS_ASSERT(block[TEST_RESULT_SLOT] == 77);
#endif
    }

    // The accessors refuse a NULL output, a register the CPU does not have and
    // a fault without a context.
    void test_registerErrors()
    {
#if defined(TEST_REGISTERS)
        sProbeRecord rec;
        memset(&rec, 0, sizeof(rec));
        TESTS_ASSERT(cFaultCatcher::install(probeErrors, &rec) == 0);
        TESTS_ASSERT(signalSelf(SIGFPE) == 0);
        cFaultCatcher::uninstall();

        TESTS_ASSERT(rec.hasContext);
        TESTS_ASSERT(rec.rcBadNumber == -EINVAL);
        TESTS_ASSERT(rec.rcNullValue == -EINVAL);
        TESTS_ASSERT(rec.rcNullPc == -EINVAL);
        TESTS_ASSERT(rec.rcNoContextPc == -EINVAL);
        TESTS_ASSERT(rec.rcNoContextSet == -EINVAL);
        TESTS_ASSERT(rec.rcNoContextReg == -EINVAL);
#endif
    }

#if defined(__aarch64__) || defined(__x86_64__)
    // The callback of the concurrent test: it counts the faults and skips each
    // load. The counter is shared by the threads, so it is updated atomically.
    static bool countAndSkip(const sFault& fault, void* context)
    {
        volatile uint32* count = static_cast<volatile uint32*>(context);
        __atomic_add_fetch(count, 1, __ATOMIC_ACQ_REL);
        return cFaultCatcher::setPc(fault, fault.pc + TEST_LOAD_LENGTH) == 0;
    }
#endif

    // Two threads fault repeatedly and at the same time with one callback. The
    // handler is installed for every thread, so neither thread's fault ends the
    // process, every register check passes and every fault is counted.
    void test_concurrentFaults()
    {
#if defined(__aarch64__) || defined(__x86_64__)
        volatile uint32 count = 0;
        TESTS_ASSERT(cFaultCatcher::install(countAndSkip, (void*)&count) == 0);

        sFaultThread a = { 0, 500 };
        sFaultThread b = { 0, 500 };
        pthread_t ta;
        pthread_t tb;
        TESTS_ASSERT(pthread_create(&ta, NULL, faultThread, &a) == 0);
        TESTS_ASSERT(pthread_create(&tb, NULL, faultThread, &b) == 0);
        TESTS_ASSERT(pthread_join(ta, NULL) == 0);
        TESTS_ASSERT(pthread_join(tb, NULL) == 0);
        cFaultCatcher::uninstall();

        TESTS_ASSERT(a.bad == 0);
        TESTS_ASSERT(b.bad == 0);
        TESTS_ASSERT(count == 1000);
#endif
    }

    // A fault inside the callback ends the process as it did before the handler
    // was kept for every thread: the child dies by the fault signal and never
    // reaches its exit.
    void test_faultInCallbackEndsProcess()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(pageSize);
        mem.protectNoAccess(0, pageSize);

        const pid_t pid = fork();
        TESTS_ASSERT(pid >= 0);
        if (pid == 0)
        {
            cFaultCatcher::install(faultInside, mem.getBase());
            storeByte(mem.getBase());
            _exit(3);
        }
        int status = 0;
        TESTS_ASSERT(waitpid(pid, &status, 0) == pid);
        TESTS_ASSERT(WIFSIGNALED(status));
        // A protection failure is SIGSEGV on Linux and SIGBUS on macOS
        TESTS_ASSERT(WTERMSIG(status) == SIGSEGV || WTERMSIG(status) == SIGBUS);
    }

    virtual void test()
    {
        test_installReturns();
        test_replacement();
        test_syntheticSignal();
        test_uninstallRestores();
        test_faultProgramCounter();
        test_repairedFaultsRearm();
        test_faultRegisters();
        test_registerErrors();
        test_concurrentFaults();
        test_faultInCallbackEndsProcess();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestFaultCatcher g_globalTestFaultCatcher;

} // namespace

#elif defined(XSTL_WINDOWS)

#include "xStl/os/atomic.h"
#include "xStl/os/faultCatcher.h"
#include "xStl/os/thread.h"
#include "xStl/stream/ioStream.h"

// Prints the condition and line of a failed check, then fails it as TESTS_ASSERT does
// printf and fflush, so that the line reaches the CI log before the exception ends the run
#define WIN_ASSERT(cond) \
    do { const bool winOk = (cond) ? true : false; \
         if (!winOk) { printf("faultCatcher windows check failed: %s (line %d)\n", #cond, __LINE__); fflush(stdout); } \
         TESTS_ASSERT(winOk); } while (0)

// Prints the test's name and flushes before it runs, so a failure names its test
#define WIN_RUN(test) \
    do { printf("faultCatcher windows: running %s\n", #test); fflush(stdout); test(); } while (0)

// The register probe is assembly: faultCatcherX64.asm on x64 and
// faultCatcherArm64.asm on ARM64, both assembled by the CMake and MSBuild test
// builds. Win32 has no probe, so its tests cover the filter only.
#if defined(_M_X64) || defined(_M_ARM64)
#define WIN_REGISTERS 1
extern "C" void xstlPlantAndLoad(uint64* block);
extern "C" uint64 xstlResumeAddress(void);
#endif

namespace {

#define WIN_BLOCK_SIZE 40
#define WIN_RESULT_SLOT 34
#define WIN_FAULT_SLOT 35

// Where the probe resumes, set by the test before the first probe.
uint64 g_winResume = 0;

// The faults that the concurrent test skips, counted by both threads.
uint32 g_winFaults = 0;

// What a test callback saw. The filter runs on the faulting thread.
struct sWinRecord
{
    volatile uint32 calls;  ///< How many times the callback ran.
    sFault last;            ///< The fault of the last call.
    cVirtualMemory* mem;    ///< The region whose page is repaired.
};

// Makes the page of the fault writable and returns true, so that the store
// retries and succeeds.
bool winRestorePage(const sFault& fault, void* context)
{
    sWinRecord* rec = static_cast<sWinRecord*>(context);
    rec->last = fault;
    rec->calls = rec->calls + 1;
    const uint64 pageSize = cVirtualMemory::getPageSize();
    const uint64 offset = (fault.address - (uint64)(uintptr_t)rec->mem->getBase())
                          & ~(pageSize - 1);
    rec->mem->protect(offset, pageSize, true, true);
    return true;
}

// The store that faults. It must not be inlined: the test checks that the
// program counter lies near it.
__declspec(noinline) void winStoreByte(volatile uint8* p)
{
    *p = 0x5A;
}

#if defined(WIN_REGISTERS)

#if defined(_M_X64)
// Register n is the DWARF number: rax 0, rdx 1, rcx 2, rsp 7, r8 to r11 8 to
// 11, rip 16. The probe plants rax, rdx, rcx, r8 to r11 (r11 is the block) and
// rdx is the protected page.
#define WIN_REGISTER_COUNT 17
#define WIN_BASE_REGISTER 11
#define WIN_FAULT_REGISTER 1
#else
// Register n is x0 to x30, and 31 is sp. The probe plants x0 to x17 (x16 is the
// block, x17 the protected page).
#define WIN_REGISTER_COUNT 32
#define WIN_BASE_REGISTER 16
#define WIN_FAULT_REGISTER 17
#endif

// True when the probe plants register n. The others keep the C library's values.
bool winIsPlanted(uint32 n)
{
#if defined(_M_X64)
    return n == 0 || n == 1 || n == 2 || (n >= 8 && n <= 11);
#else
    return n <= 17;
#endif
}

// Counts the registers of the fault that differ from the planted block. The
// stack pointer must be non-zero, the program counter must equal fault.pc, and
// every register that the probe does not plant is not compared.
uint32 winCountMismatches(const sFault& fault, const uint64* block)
{
    uint32 bad = 0;
    for (uint32 n = 0; n < WIN_REGISTER_COUNT; n++)
    {
        uint64 value = 0;
        if (cFaultCatcher::getRegister(fault, n, &value) != 0)
        {
            bad++;
            continue;
        }
#if defined(_M_X64)
        if (n == 7)
        {
            // rsp
            if (value == 0)
            {
                bad++;
            }
            continue;
        }
        if (n == 16)
        {
            // rip
            if (value != fault.pc)
            {
                bad++;
            }
            continue;
        }
#else
        if (n == 31)
        {
            // sp
            if (value == 0)
            {
                bad++;
            }
            continue;
        }
#endif
        if (winIsPlanted(n) && value != block[n])
        {
            bad++;
        }
    }
    return bad;
}

// Fills a block for xstlPlantAndLoad: distinct values, the block as the base
// register and the protected page as the faulting address.
void winFillBlock(uint64* block, const void* page)
{
    memset(block, 0, sizeof(uint64) * WIN_BLOCK_SIZE);
    for (uint32 n = 0; n < 32; n++)
    {
        block[n] = 0x1000 + 0x10 * n;
    }
    block[WIN_BASE_REGISTER] = (uint64)(uintptr_t)block;
    block[WIN_FAULT_REGISTER] = (uint64)(uintptr_t)page;
}

// What the register callback saw. It skips the load by moving pc to the resume.
struct sWinSkipRecord
{
    volatile uint32 calls;  ///< How many times the callback ran.
    const uint64* block;    ///< The planted values.
    uint64 faultPc;         ///< fault.pc as the callback received it.
    uint64 pc;              ///< The program counter getPc read.
    uint32 mismatches;      ///< Registers that differ from the block.
    int32 rcPc;             ///< getPc's result.
    int32 rcRegisterEnd;    ///< getRegister on the first number past the CPU's last.
    int32 rcSet;            ///< setPc's result.
};

// Records the registers of the first fault and skips the load. A second call
// means that the skip did not work: the callback then returns false, so the
// process ends instead of looping on the same load.
bool winSkipLoad(const sFault& fault, void* context)
{
    sWinSkipRecord* rec = static_cast<sWinSkipRecord*>(context);
    rec->calls = rec->calls + 1;
    if (rec->calls != 1)
    {
        return false;
    }
    rec->faultPc = fault.pc;
    rec->mismatches = winCountMismatches(fault, rec->block);
    rec->rcPc = cFaultCatcher::getPc(fault, &rec->pc);
    uint64 unused = 0;
    rec->rcRegisterEnd = cFaultCatcher::getRegister(fault, WIN_REGISTER_COUNT, &unused);
    rec->rcSet = cFaultCatcher::setPc(fault, g_winResume);
    return rec->rcSet == 0;
}

// The callback of the concurrent test: it counts the fault and skips the load.
bool winCountAndSkip(const sFault& fault, void* context)
{
    (void)context;
    cAtomic::addFetch(&g_winFaults, 1u);
    return cFaultCatcher::setPc(fault, g_winResume) == 0;
}

// What the error probe saw on a synthetic signal.
struct sWinProbeRecord
{
    int32 rcBadNumber;      ///< getRegister with a number the CPU does not have.
    int32 rcNullValue;      ///< getRegister with a NULL output.
    int32 rcNullPc;         ///< getPc with a NULL output.
    int32 rcNoContextPc;    ///< getPc on a fault without a context.
    int32 rcNoContextSet;   ///< setPc on a fault without a context.
    int32 rcNoContextReg;   ///< getRegister on a fault without a context.
    bool hasContext;        ///< The synthetic signal carries a context.
};

// Probes the error results of the register accessors, then resumes after the
// faulting load. Without the resume the store would fault again, forever.
bool winProbeErrors(const sFault& fault, void* context)
{
    sWinProbeRecord* rec = static_cast<sWinProbeRecord*>(context);
    uint64 value = 0;
    rec->hasContext = fault.context != NULL;
    rec->rcBadNumber = cFaultCatcher::getRegister(fault, 99, &value);
    rec->rcNullValue = cFaultCatcher::getRegister(fault, 0, NULL);
    rec->rcNullPc = cFaultCatcher::getPc(fault, NULL);
    sFault detached = fault;
    detached.context = NULL;
    rec->rcNoContextPc = cFaultCatcher::getPc(detached, &value);
    rec->rcNoContextSet = cFaultCatcher::setPc(detached, 0);
    rec->rcNoContextReg = cFaultCatcher::getRegister(detached, 0, &value);
    return cFaultCatcher::setPc(fault, g_winResume) == 0;
}

// One thread of the concurrent test: it makes its faulting loads on its own
// protected page and checks each result.
struct sWinFaultThread
{
    uint32 bad;     ///< Rounds whose result was not 77.
    uint32 rounds;  ///< How many probes the thread makes.
};

void* winFaultThread(void* arg)
{
    sWinFaultThread* thread = static_cast<sWinFaultThread*>(arg);
    const uint64 pageSize = cVirtualMemory::getPageSize();
    cVirtualMemory mem(pageSize);
    mem.protectNoAccess(0, pageSize);
    uint64 block[WIN_BLOCK_SIZE];
    for (uint32 i = 0; i < thread->rounds; i++)
    {
        winFillBlock(block, mem.getBase());
        xstlPlantAndLoad(block);
        if (block[WIN_RESULT_SLOT] != 77)
        {
            thread->bad++;
        }
    }
    return NULL;
}

#endif // WIN_REGISTERS

class cTestFaultCatcher : public cTestObject
{
public:
    // install returns 0 and rejects a NULL callback; installOnThisThread is idempotent.
    void test_winInstallReturns()
    {
        sWinRecord rec;
        memset(&rec, 0, sizeof(rec));
        WIN_ASSERT(cFaultCatcher::install(NULL, &rec) == -EINVAL);
        WIN_ASSERT(cFaultCatcher::install(winRestorePage, &rec) == 0);
        WIN_ASSERT(cFaultCatcher::installOnThisThread() == 0);
        WIN_ASSERT(cFaultCatcher::installOnThisThread() == 0);
        cFaultCatcher::uninstall();
        cFaultCatcher::uninstall();
    }

    // A store to a page with no access is an access violation. The filter
    // reports it as FAULT_KIND_SEGV with the address of the page and a
    // program counter; the callback makes the page writable and the store retries.
    void test_winAccessViolation()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(2 * pageSize);
        mem.protectNoAccess(0, pageSize);

        sWinRecord rec;
        memset(&rec, 0, sizeof(rec));
        rec.mem = &mem;
        WIN_ASSERT(cFaultCatcher::install(winRestorePage, &rec) == 0);
        winStoreByte(mem.getBase());
        cFaultCatcher::uninstall();

        WIN_ASSERT(rec.calls == 1);
        WIN_ASSERT(rec.last.kind == FAULT_KIND_SEGV);
        WIN_ASSERT(rec.last.address == (uint64)(uintptr_t)mem.getBase());
        // EXCEPTION_ACCESS_VIOLATION (0xC0000005) is the code of the fault
        WIN_ASSERT(rec.last.code == 0xC0000005u);
        WIN_ASSERT(rec.last.pc != 0);
        WIN_ASSERT(*mem.getBase() == 0x5A);
    }

    // Two access violations on two pages, each repaired by the callback. The
    // second is caught only because the filter stays installed after a
    // repaired fault.
    void test_winRepairedFaultsRearm()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(3 * pageSize);
        mem.protectNoAccess(0, 2 * pageSize);

        sWinRecord rec;
        memset(&rec, 0, sizeof(rec));
        rec.mem = &mem;
        WIN_ASSERT(cFaultCatcher::install(winRestorePage, &rec) == 0);
        winStoreByte(mem.getBase());
        winStoreByte(mem.getBase() + pageSize);
        cFaultCatcher::uninstall();

        WIN_ASSERT(rec.calls == 2);
        WIN_ASSERT(rec.last.kind == FAULT_KIND_SEGV);
        WIN_ASSERT(rec.last.address == (uint64)(uintptr_t)(mem.getBase() + pageSize));
        WIN_ASSERT(mem.getBase()[0] == 0x5A);
        WIN_ASSERT(mem.getBase()[pageSize] == 0x5A);
    }

#if defined(WIN_REGISTERS)
    // Every planted register reads back the value planted before the faulting
    // load, the stack pointer is non-zero, the program counter equals fault.pc
    // and lies just before the resume address. The skip then runs the code after
    // the load, which stores 77 in the result slot.
    void test_winFaultRegisters()
    {
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(2 * pageSize);
        mem.protectNoAccess(0, pageSize);
        uint64 block[WIN_BLOCK_SIZE];
        winFillBlock(block, mem.getBase());

        sWinSkipRecord rec;
        memset(&rec, 0, sizeof(rec));
        rec.block = block;
        WIN_ASSERT(cFaultCatcher::install(winSkipLoad, &rec) == 0);
        xstlPlantAndLoad(block);
        cFaultCatcher::uninstall();

        WIN_ASSERT(rec.calls == 1);
        WIN_ASSERT(rec.mismatches == 0);
        WIN_ASSERT(rec.rcPc == 0);
        WIN_ASSERT(rec.pc == rec.faultPc);
        WIN_ASSERT(rec.rcRegisterEnd == -EINVAL);
        WIN_ASSERT(rec.rcSet == 0);
        // The program counter is the load that the probe stored in the block
        WIN_ASSERT(rec.pc == block[WIN_FAULT_SLOT]);
        WIN_ASSERT(block[WIN_RESULT_SLOT] == 77);
    }

    // The accessors refuse a NULL output, a register the CPU does not have and
    // a fault without a context.
    void test_winRegisterErrors()
    {
        sWinProbeRecord rec;
        memset(&rec, 0, sizeof(rec));
        WIN_ASSERT(cFaultCatcher::install(winProbeErrors, &rec) == 0);
        // The planted load faults, and the callback probes the accessors of that fault
        const uint64 pageSize = cVirtualMemory::getPageSize();
        cVirtualMemory mem(2 * pageSize);
        mem.protectNoAccess(0, pageSize);
        uint64 block[WIN_BLOCK_SIZE];
        winFillBlock(block, mem.getBase());
        xstlPlantAndLoad(block);
        cFaultCatcher::uninstall();

        WIN_ASSERT(rec.hasContext);
        WIN_ASSERT(rec.rcBadNumber == -EINVAL);
        WIN_ASSERT(rec.rcNullValue == -EINVAL);
        WIN_ASSERT(rec.rcNullPc == -EINVAL);
        WIN_ASSERT(rec.rcNoContextPc == -EINVAL);
        WIN_ASSERT(rec.rcNoContextSet == -EINVAL);
        WIN_ASSERT(rec.rcNoContextReg == -EINVAL);
    }

    // Two threads fault repeatedly at the same time with one callback. Every
    // register check passes and every fault is counted.
    void test_winConcurrentFaults()
    {
        cAtomic::store(&g_winFaults, 0u);
        WIN_ASSERT(cFaultCatcher::install(winCountAndSkip, NULL) == 0);

        sWinFaultThread a = { 0, 500 };
        sWinFaultThread b = { 0, 500 };
        cThread ta;
        cThread tb;
        WIN_ASSERT(ta.tryExecute(winFaultThread, &a, 0) == 0);
        WIN_ASSERT(tb.tryExecute(winFaultThread, &b, 0) == 0);
        ta.wait();
        tb.wait();
        cFaultCatcher::uninstall();

        WIN_ASSERT(a.bad == 0);
        WIN_ASSERT(b.bad == 0);
        WIN_ASSERT(cAtomic::load(&g_winFaults) == 1000);
    }
#endif // WIN_REGISTERS

    virtual void test()
    {
#if defined(WIN_REGISTERS)
        g_winResume = xstlResumeAddress();
#endif
        WIN_RUN(test_winInstallReturns);
        WIN_RUN(test_winAccessViolation);
        WIN_RUN(test_winRepairedFaultsRearm);
#if defined(WIN_REGISTERS)
        WIN_RUN(test_winFaultRegisters);
        WIN_RUN(test_winRegisterErrors);
        WIN_RUN(test_winConcurrentFaults);
#endif
        // Checked by name in the CI log: a run without this line did not test the catcher
        cout << "faultCatcher windows tests: ran" << endl;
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
