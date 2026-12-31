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

#ifndef __TBA_STL_OS_FAULTCATCHER_H
#define __TBA_STL_OS_FAULTCATCHER_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file faultCatcher.h
 * @brief Report a CPU fault (segmentation fault, bus error, illegal
 *    instruction, arithmetic fault) with its program counter and address to a
 *    callback that runs in the fault context.
 *
 * @details The callback runs on the faulting thread: inside the signal handler
 *    on Unix, inside the unhandled-exception filter on Windows. Only
 *    async-signal-safe operations are safe there: plain reads, atomics,
 *    write(2), _exit(2). No allocation, locks, exceptions or xStl streams.
 *
 *    The callback returns true when it has repaired the cause, so that the
 *    faulting instruction runs again, or false when it has not. On false the
 *    fault goes on to the default action, which ends the process: Unix restores
 *    SIG_DFL, unblocks the signal and raises it again; Windows continues the
 *    exception search. A fault the callback repairs is caught again, so one
 *    install() serves any number of faults.
 *
 *    Unix: SIGSEGV, SIGBUS, SIGILL and SIGFPE. The handler stays installed for
 *    every thread, so the callback may run on several threads at once. A fault
 *    on a thread inside its own callback is not passed to the callback again:
 *    the process ends. At most 64 callbacks run at once; a fault that finds
 *    the table full ends the process. A fault after a false return, or while
 *    the handler is not installed, ends the process as before install(). Threads with an alternate signal stack
 *    (the caller of install(), or any thread after installOnThisThread()) still
 *    reach the callback on a stack overflow. The program counter is read on
 *    Linux x86-64, arm64 and riscv64 and on macOS x86-64 and arm64; on other
 *    CPUs it is 0. The address is reported for SIGSEGV and SIGBUS raised by the hardware
 *    only. Signal numbers in sFault::signo are the host's own numbers. An
 *    access that violates the protection of a mapped page is SIGSEGV on Linux
 *    and SIGBUS on macOS, so code that must treat both alike tests the
 *    protection fault of both kinds.
 *
 *    Windows: access violation, in-page error, stack overflow, illegal and
 *    privileged instruction, integer divide and floating-point exceptions;
 *    other exceptions are not handled here. sFault::signo is the Linux number
 *    of the matching Unix signal, a best-effort value for logs only, and
 *    sFault::code is the NTSTATUS exception code. The filter sees only
 *    exceptions no __try block handled and is not called under a debugger.
 *    The program counter is read on x86-64 and arm64. Handlers are
 *    process-wide, so installOnThisThread() does nothing. The callback may run
 *    on several threads at once. A fault on the same thread inside the callback
 *    is not passed to the callback again: the search goes on and the process ends.
 *
 *    Signal ownership: the synchronous faults SIGSEGV, SIGBUS, SIGILL and
 *    SIGFPE belong to this class. cFaultCatcher and cPosixSignals::installCatcher()
 *    must not both own them: installCatcher() refuses them. Requests from
 *    outside the process go to cProcessSignals, and asynchronous signals that
 *    only set bits go to cPosixSignals.
 *
 *    Portable code classifies a fault by sFault::kind. An in-page error, an
 *    I/O failure on a mapped page, is reported as FAULT_KIND_BUS on Windows,
 *    as SIGBUS is on Unix. A stack overflow is FAULT_KIND_SEGV on both.
 *
 *    The handler and the context are stored separately, so a fault raised
 *    while install() replaces them may see the new handler with the old context.
 *
 *    Register access: getPc(), setPc() and getRegister() work on the native
 *    context record in sFault::context, and only while the callback runs. The
 *    register numbers are those of the DWARF mapping of each CPU: x86-64 0 to
 *    16 are rax, rdx, rcx, rbx, rsi, rdi, rbp, rsp, r8 to r15 and rip (16);
 *    arm64 0 to 30 are x0 to x30 and 31 is sp; riscv64 0 to 31 are x0 to x31,
 *    and x0 always reads 0. The program counter has no number on arm64 and
 *    riscv64: it is read and set with getPc() and setPc(). Unix on x86-64 and
 *    arm64 (Linux and macOS) and on riscv64 (Linux), and Windows on x86-64 and
 *    arm64, support them; other platforms return -ENOSYS, including 32-bit
 *    x86 and 32-bit ARM.
 *
 * @author Elad Raz
 */
#include "xStl/types.h"

/**
 * @brief The portable kind of a fault, the same on every platform. The values
 *    follow the order of the Unix signals SIGSEGV, SIGBUS, SIGILL and SIGFPE.
 */
enum {
    FAULT_KIND_SEGV = 0,    ///< Invalid memory access (SIGSEGV).
    FAULT_KIND_BUS = 1,     ///< Bus error or failed page read (SIGBUS).
    FAULT_KIND_ILL = 2,     ///< Illegal or privileged instruction (SIGILL).
    FAULT_KIND_FPE = 3      ///< Arithmetic fault (SIGFPE).
};

/**
 * @brief One CPU fault, as reported to a FaultHandler.
 */
struct sFault
{
    int32 signo;    ///< The native Unix signal. On Windows, the Linux number of the
                    ///< matching signal: best effort, for logs only.
    uint8 kind;     ///< The portable fault kind, FAULT_KIND_*. Classify faults by this.
    uint64 pc;      ///< The faulting program counter, or 0 when unknown.
    uint64 address; ///< The faulting data address, or 0 if none.
    uint32 code;    ///< si_code on Unix; the NTSTATUS exception code on Windows.
    void* context;  ///< The host's native context record: ucontext_t* on Unix,
                    ///< CONTEXT* on Windows. Valid only during the callback. Read
                    ///< it with getPc() and getRegister(), change it with setPc().
};

/**
 * @brief The callback for a fault. It runs in the fault context.
 *
 * @param fault The fault. It is valid only for the duration of the call.
 * @param context The pointer given to cFaultCatcher::install().
 * @return true when the callback has repaired the cause and the faulting
 *    instruction should run again; false to let the fault take its default
 *    action, which ends the process.
 */
typedef bool (*FaultHandler)(const sFault& fault, void* context);

/**
 * @brief Install and remove the process-wide fault callback.
 */
class cFaultCatcher
{
public:
    /**
     * @brief Install the callback for the fault signals or exceptions.
     *
     * @details A second call replaces the handler and the context of the
     *    first. On Unix the calling thread also gets an alternate signal
     *    stack; other threads need installOnThisThread() to get one.
     *
     * @param handler The callback. NULL gives -EINVAL.
     * @param context The pointer passed to the callback.
     *
     * @return 0, -EINVAL for a NULL handler, or another -errno (Unix).
     */
    static int32 install(FaultHandler handler, void* context);

    /**
     * @brief Give the calling thread an alternate signal stack so that the
     *    callback can run after a stack overflow on that thread. Unix only;
     *    on Windows the filter is process-wide and this returns 0.
     *
     * @details Idempotent. The stack is released when the thread exits, and
     *    uninstall() leaves it in place. Calls from other threads do not
     *    affect it.
     *
     * @return 0 or -errno.
     */
    static int32 installOnThisThread();

    /**
     * @brief Remove the callback and restore the previous dispositions. A
     *    fault after this call behaves as it did before install(). Calling it
     *    without install() does nothing.
     */
    static void uninstall();

    /**
     * @brief Read the program counter from the context of a fault.
     *
     * @details Supported on Linux and macOS x86-64 and arm64 and on Linux
     *    riscv64, and on Windows x86-64 and arm64. Elsewhere (32-bit x86 and
     *    ARM, for example) it returns -ENOSYS.
     *
     * @param fault A fault passed to the callback, with its context.
     * @param pc Receives the program counter as it is in the context now.
     *
     * @return 0, -EINVAL for a NULL pc or a fault without a context, or
     *    -ENOSYS on a platform without register access.
     */
    static int32 getPc(const sFault& fault, uint64* pc);

    /**
     * @brief Set the program counter in the context of a fault. The fault
     *    resumes at pc when the callback returns true.
     *
     * @details Supported on the CPUs and systems of getPc(): Linux and macOS
     *    x86-64 and arm64, Linux riscv64, and Windows x86-64 and arm64.
     *    Elsewhere it returns -ENOSYS.
     *
     * @param fault A fault passed to the callback, with its context.
     * @param pc The new program counter. The caller owns its meaning.
     *
     * @return 0, -EINVAL for a fault without a context, or -ENOSYS on a
     *    platform without register access.
     */
    static int32 setPc(const sFault& fault, uint64 pc);

    /**
     * @brief Read a general register of the machine from the context of a
     *    fault. The numbers are described in the file comment.
     *
     * @details Supported on the CPUs and systems of getPc(): Linux and macOS
     *    x86-64 and arm64, Linux riscv64, and Windows x86-64 and arm64.
     *    Elsewhere it returns -ENOSYS. On riscv64 the numbers 0 to 31 are x0
     *    to x31 and x0 reads 0; on x86-64 the numbers are 0 to 16; on arm64
     *    they are 0 to 31. The program counter is not a register number on
     *    arm64 and riscv64: use getPc().
     *
     * @param fault A fault passed to the callback, with its context.
     * @param n The register number, 0 to 16 on x86-64, 0 to 31 on arm64 and
     *    0 to 31 on riscv64.
     * @param value Receives the register.
     *
     * @return 0, -EINVAL for a NULL value, a fault without a context or a
     *    number the CPU does not have, or -ENOSYS on a platform without
     *    register access.
     */
    static int32 getRegister(const sFault& fault, uint32 n, uint64* value);
};

/** @} */
#endif // __TBA_STL_OS_FAULTCATCHER_H
