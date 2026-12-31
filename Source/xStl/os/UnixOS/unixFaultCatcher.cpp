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
 * unixFaultCatcher.cpp
 *
 * UNIX implementation of cFaultCatcher, on sigaction and an alternate stack.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come before xStl/types.h, which defines the 'uint' macro.
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/ucontext.h>

#include "xStl/types.h"
#include "xStl/exceptions.h"
#include "xStl/except/exception.h"
#include "xStl/os/virtualMemory.h"
#include "xStl/os/faultCatcher.h"

#if defined(XSTL_LINUX)

namespace {

// The fault signals, in the order of the FAULT_KIND_* values.
const int g_faultSignals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
const int g_faultCount = (int)(sizeof(g_faultSignals) / sizeof(g_faultSignals[0]));
const uint64 g_altStackSize = 64 * 1024;

// The callback, replaced by install() under g_lock and read by the handler.
volatile FaultHandler g_handler = NULL;
void* volatile g_context = NULL;

// The dispositions from before the first install(), restored by uninstall().
struct sigaction g_previous[g_faultCount];
// The disposition that arms every fault signal. Built by the first install()
// and read by the handler.
struct sigaction g_armed;
bool g_installed = false;
pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

// Each thread's alternate stack: a cVirtualMemory whose lowest page is a guard.
pthread_key_t g_altKey;
pthread_once_t g_altOnce = PTHREAD_ONCE_INIT;

// Key destructor. Disables the stack before it is released, so that no fault
// during thread exit runs on memory being freed.
void releaseAltStack(void* value)
{
    stack_t disable;
    memset(&disable, 0, sizeof(disable));
    disable.ss_flags = SS_DISABLE;
    sigaltstack(&disable, NULL);
    delete static_cast<cVirtualMemory*>(value);
}

void createAltKey()
{
    pthread_key_create(&g_altKey, releaseAltStack);
}

// The program counter from the signal context: REG_RIP on Linux x86-64,
// uc_mcontext.pc on Linux arm64, gregs[REG_PC] on Linux RISC-V, and the Darwin
// __ss state (uc_mcontext is a pointer there). Other CPUs give 0.
uint64 readPc(const void* context)
{
    if (context == NULL)
    {
        return 0;
    }
    const ucontext_t* uc = static_cast<const ucontext_t*>(context);
#if defined(__linux__) && defined(__x86_64__)
    return (uint64)uc->uc_mcontext.gregs[REG_RIP];
#elif defined(__linux__) && defined(__aarch64__)
    return (uint64)uc->uc_mcontext.pc;
#elif defined(__linux__) && defined(__riscv)
    return (uint64)uc->uc_mcontext.__gregs[REG_PC];
#elif defined(__APPLE__) && defined(__x86_64__)
    return (uint64)uc->uc_mcontext->__ss.__rip;
#elif defined(__APPLE__) && defined(__aarch64__)
    return (uint64)uc->uc_mcontext->__ss.__pc;
#else
    (void)uc;
    return 0;
#endif
}

// Register access from the context record is built for these CPUs and
// systems. Elsewhere the public accessors return -ENOSYS.
#if defined(__APPLE__) && (defined(__x86_64__) || defined(__aarch64__))
#define XSTL_FAULT_REGISTERS 1
#elif defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__) || (defined(__riscv) && __riscv_xlen == 64))
#define XSTL_FAULT_REGISTERS 1
#endif

#if defined(XSTL_FAULT_REGISTERS)

// Reads general register n of the context, numbered as the DWARF mapping of
// the CPU (x86-64: 0 to 16, rip last; arm64: 0 to 31, sp last; riscv64: 0 to
// 31, x0 to x31). The program counter of riscv64 has no number, as on arm64.
// Returns false for a number the CPU does not have.
bool readRegister(const ucontext_t* uc, uint32 n, uint64* value)
{
#if defined(__linux__) && defined(__x86_64__)
    // DWARF number to the REG_* index of gregs, from <sys/ucontext.h>.
    static const int greg[] = { REG_RAX, REG_RDX, REG_RCX, REG_RBX, REG_RSI, REG_RDI,
                                REG_RBP, REG_RSP, REG_R8, REG_R9, REG_R10, REG_R11,
                                REG_R12, REG_R13, REG_R14, REG_R15, REG_RIP };
    if (n >= sizeof(greg) / sizeof(greg[0]))
    {
        return false;
    }
    *value = (uint64)uc->uc_mcontext.gregs[greg[n]];
    return true;
#elif defined(__linux__) && defined(__aarch64__)
    if (n < 31)
    {
        *value = (uint64)uc->uc_mcontext.regs[n];
        return true;
    }
    if (n == 31)
    {
        *value = (uint64)uc->uc_mcontext.sp;
        return true;
    }
    return false;
#elif defined(__linux__) && defined(__riscv)
    // gregs[REG_PC] is the pc and gregs[n] is x(n) for n from 1 to 31. x0 is
    // hardwired to zero and is not saved in the context.
    if (n == 0)
    {
        *value = 0;
        return true;
    }
    if (n < 32)
    {
        *value = (uint64)uc->uc_mcontext.__gregs[n];
        return true;
    }
    return false;
#elif defined(__APPLE__) && defined(__x86_64__)
#define XSTL_REG_CASE(number, field) \
    case number: *value = (uint64)uc->uc_mcontext->__ss.field; return true;
    switch (n)
    {
    XSTL_REG_CASE(0, __rax)
    XSTL_REG_CASE(1, __rdx)
    XSTL_REG_CASE(2, __rcx)
    XSTL_REG_CASE(3, __rbx)
    XSTL_REG_CASE(4, __rsi)
    XSTL_REG_CASE(5, __rdi)
    XSTL_REG_CASE(6, __rbp)
    XSTL_REG_CASE(7, __rsp)
    XSTL_REG_CASE(8, __r8)
    XSTL_REG_CASE(9, __r9)
    XSTL_REG_CASE(10, __r10)
    XSTL_REG_CASE(11, __r11)
    XSTL_REG_CASE(12, __r12)
    XSTL_REG_CASE(13, __r13)
    XSTL_REG_CASE(14, __r14)
    XSTL_REG_CASE(15, __r15)
    XSTL_REG_CASE(16, __rip)
    default:
        return false;
    }
#undef XSTL_REG_CASE
#else // Darwin arm64
    if (n < 29)
    {
        *value = (uint64)uc->uc_mcontext->__ss.__x[n];
        return true;
    }
    switch (n)
    {
    case 29: *value = (uint64)uc->uc_mcontext->__ss.__fp; return true;
    case 30: *value = (uint64)uc->uc_mcontext->__ss.__lr; return true;
    case 31: *value = (uint64)uc->uc_mcontext->__ss.__sp; return true;
    default: return false;
    }
#endif
}

// Writes the program counter of the context.
void writePc(ucontext_t* uc, uint64 pc)
{
#if defined(__linux__) && defined(__x86_64__)
    uc->uc_mcontext.gregs[REG_RIP] = (greg_t)pc;
#elif defined(__linux__) && defined(__aarch64__)
    uc->uc_mcontext.pc = pc;
#elif defined(__linux__) && defined(__riscv)
    uc->uc_mcontext.__gregs[REG_PC] = (uint64)pc;
#elif defined(__APPLE__) && defined(__x86_64__)
    uc->uc_mcontext->__ss.__rip = pc;
#else // Darwin arm64
    uc->uc_mcontext->__ss.__pc = pc;
#endif
}

#endif // XSTL_FAULT_REGISTERS

// True when si_code says that a program sent the signal (kill, tkill, a queue
// or a timer) instead of the hardware raising it. Linux reports these with
// codes <= 0; Darwin reports them with SI_USER and its relatives, which are
// 0x10001 and above, while its hardware codes are small positive numbers.
bool isSentSignal(const siginfo_t* info)
{
    return info->si_code <= 0 || info->si_code >= 0x10000;
}

// The data address. si_addr is the instruction for SIGILL and SIGFPE, and it
// is meaningless for a signal a program sent, so only hardware SIGSEGV and
// SIGBUS report it.
uint64 readAddress(int signo, const siginfo_t* info)
{
    if (info == NULL || isSentSignal(info) || (signo != SIGSEGV && signo != SIGBUS))
    {
        return 0;
    }
    return (uint64)(uintptr_t)info->si_addr;
}

// The FAULT_KIND_* of a fault signal: its index in g_faultSignals.
uint8 kindForSignal(int signo)
{
    for (int i = 0; i < g_faultCount; i++)
    {
        if (g_faultSignals[i] == signo)
        {
            return (uint8)i;
        }
    }
    return FAULT_KIND_SEGV;
}

// The threads whose callback is running, as pthread_self() values. A slot is
// claimed by its own thread with a compare-and-swap and cleared by it, so a
// fault on a thread finds its own id there when it happens inside the callback.
const int g_guardSlots = 64;
uintptr_t g_guard[g_guardSlots];

// True when the thread is in its callback already.
bool inCallback(uintptr_t self)
{
    for (int i = 0; i < g_guardSlots; i++)
    {
        if (__atomic_load_n(&g_guard[i], __ATOMIC_ACQUIRE) == self)
        {
            return true;
        }
    }
    return false;
}

// Claims a free slot for the thread. False when the table is full.
bool claimSlot(uintptr_t self)
{
    for (int i = 0; i < g_guardSlots; i++)
    {
        uintptr_t expected = 0;
        if (__atomic_compare_exchange_n(&g_guard[i], &expected, self, false,
                                        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        {
            return true;
        }
    }
    return false;
}

// Frees the thread's slot.
void releaseSlot(uintptr_t self)
{
    for (int i = 0; i < g_guardSlots; i++)
    {
        if (__atomic_load_n(&g_guard[i], __ATOMIC_ACQUIRE) == self)
        {
            __atomic_store_n(&g_guard[i], (uintptr_t)0, __ATOMIC_RELEASE);
            return;
        }
    }
}

// Async-signal-safe: loads, the callback, signal, sigprocmask and raise, with
// errno kept. The handler stays installed for every thread, so faults on other
// threads reach the callback while one callback runs. A fault on a thread
// inside its own callback is not passed on again: it takes the default action,
// which ends the process. The table being full has the same result. A repaired
// fault returns and the faulting instruction retries. Any other fault takes the
// default action: SIG_DFL is set, the signal is unblocked, and the signal is
// raised again.
void faultTrampoline(int signo, siginfo_t* info, void* context)
{
    int savedErrno = errno;
    FaultHandler handler = g_handler;
    bool repaired = false;
    const uintptr_t self = (uintptr_t)pthread_self();
    if (handler != NULL && !inCallback(self) && claimSlot(self))
    {
        sFault fault;
        fault.signo = signo;
        fault.kind = kindForSignal(signo);
        fault.pc = readPc(context);
        fault.address = readAddress(signo, info);
        fault.code = (info != NULL) ? (uint32)info->si_code : 0;
        fault.context = context;
        repaired = handler(fault, g_context);
        releaseSlot(self);
    }
    if (!repaired)
    {
        signal(signo, SIG_DFL);
        sigset_t unblock;
        sigemptyset(&unblock);
        sigaddset(&unblock, signo);
        sigprocmask(SIG_UNBLOCK, &unblock, NULL);
        raise(signo);
    }
    errno = savedErrno;
}

// Gives the calling thread its alternate stack, once. Returns 0 or -errno.
int32 setAltStack()
{
    pthread_once(&g_altOnce, createAltKey);
    if (pthread_getspecific(g_altKey) != NULL)
    {
        return 0;
    }
    const uint64 pageSize = cVirtualMemory::getPageSize();
    cVirtualMemory* stack = NULL;
    XSTL_TRY
    {
        stack = new cVirtualMemory(g_altStackSize + pageSize);
        stack->protectNoAccess(0, pageSize);
    }
    XSTL_CATCH(cException&)
    {
        delete stack;
        return -ENOMEM;
    }
    if (pthread_setspecific(g_altKey, stack) != 0)
    {
        delete stack;
        return -ENOMEM;
    }
    stack_t altStack;
    memset(&altStack, 0, sizeof(altStack));
    altStack.ss_sp = stack->getBase() + pageSize;
    altStack.ss_size = (size_t)(stack->getSize() - pageSize);
    if (sigaltstack(&altStack, NULL) != 0)
    {
        int32 rc = -errno;
        pthread_setspecific(g_altKey, NULL);
        delete stack;
        return rc;
    }
    return 0;
}

} // namespace

int32 cFaultCatcher::install(FaultHandler handler, void* context)
{
    if (handler == NULL)
    {
        return -EINVAL;
    }
    int32 rc = setAltStack();
    if (rc != 0)
    {
        return rc;
    }

    pthread_mutex_lock(&g_lock);
    if (!g_installed)
    {
        memset(&g_armed, 0, sizeof(g_armed));
        g_armed.sa_sigaction = faultTrampoline;
        sigemptyset(&g_armed.sa_mask);
        // SA_NODEFER: the fault signal is not blocked while the handler runs,
        // so a fault inside the callback reaches the handler, where the guard
        // ends the process. A blocked synchronous fault is not delivered on
        // every system, and the faulting instruction would run again.
        g_armed.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    }
    // The first install saves the original dispositions. Later calls only set
    // the handler again, after a non-repaired fault has set the default.
    for (int i = 0; i < g_faultCount; i++)
    {
        if (sigaction(g_faultSignals[i], &g_armed, g_installed ? NULL : &g_previous[i]) != 0)
        {
            rc = -errno;
            if (!g_installed)
            {
                for (int j = 0; j < i; j++)
                {
                    sigaction(g_faultSignals[j], &g_previous[j], NULL);
                }
            }
            pthread_mutex_unlock(&g_lock);
            return rc;
        }
    }
    g_installed = true;
    g_context = context;
    g_handler = handler;
    pthread_mutex_unlock(&g_lock);
    return 0;
}

int32 cFaultCatcher::getPc(const sFault& fault, uint64* pc)
{
#if defined(XSTL_FAULT_REGISTERS)
    if (pc == NULL || fault.context == NULL)
    {
        return -EINVAL;
    }
    *pc = readPc(fault.context);
    return 0;
#else
    (void)fault;
    (void)pc;
    return -ENOSYS;
#endif
}

int32 cFaultCatcher::setPc(const sFault& fault, uint64 pc)
{
#if defined(XSTL_FAULT_REGISTERS)
    if (fault.context == NULL)
    {
        return -EINVAL;
    }
    writePc(static_cast<ucontext_t*>(fault.context), pc);
    return 0;
#else
    (void)fault;
    (void)pc;
    return -ENOSYS;
#endif
}

int32 cFaultCatcher::getRegister(const sFault& fault, uint32 n, uint64* value)
{
#if defined(XSTL_FAULT_REGISTERS)
    if (value == NULL || fault.context == NULL)
    {
        return -EINVAL;
    }
    const ucontext_t* uc = static_cast<const ucontext_t*>(fault.context);
    return readRegister(uc, n, value) ? 0 : -EINVAL;
#else
    (void)fault;
    (void)n;
    (void)value;
    return -ENOSYS;
#endif
}

int32 cFaultCatcher::installOnThisThread()
{
    return setAltStack();
}

void cFaultCatcher::uninstall()
{
    pthread_mutex_lock(&g_lock);
    g_handler = NULL;
    g_context = NULL;
    if (g_installed)
    {
        for (int i = 0; i < g_faultCount; i++)
        {
            sigaction(g_faultSignals[i], &g_previous[i], NULL);
        }
        g_installed = false;
    }
    pthread_mutex_unlock(&g_lock);
}

#endif // XSTL_LINUX
