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

#include "xStl/xStlPrecompiled.h"
#include <errno.h>

#include "xStl/types.h"
#include "xStl/os/faultCatcher.h"

#if defined(XSTL_WINDOWS)

/*
 * winFaultCatcher.cpp
 *
 * Windows implementation of cFaultCatcher, on the unhandled-exception filter.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

namespace {

// The Linux numbers of SIGSEGV, SIGBUS, SIGILL and SIGFPE, indexed by
// FAULT_KIND_*. Windows has no signals; these are a best-effort sFault::signo.
const int32 g_linuxSigno[] = { 11, 7, 4, 8 };

// The callback and its context. Replaced by install() and read by the filter.
FaultHandler volatile g_handler = NULL;
void* volatile g_context = NULL;

// Set on a thread while its callback runs. A fault on that thread inside the
// callback is not passed on to the callback again.
__declspec(thread) bool g_inCallback = false;

// The filter installed before the first install(), restored by uninstall().
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = NULL;
bool g_installed = false;

// Maps an exception code to a FAULT_KIND_*. Returns false for an exception
// that is not a fault here, which the filter passes on.
bool kindForException(DWORD code, uint8* kind)
{
    switch (code)
    {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_STACK_OVERFLOW:
        *kind = FAULT_KIND_SEGV;
        return true;
    case EXCEPTION_IN_PAGE_ERROR:
        // A page could not be read in, which is what SIGBUS reports on Unix.
        *kind = FAULT_KIND_BUS;
        return true;
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
        *kind = FAULT_KIND_ILL;
        return true;
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
    case EXCEPTION_FLT_INVALID_OPERATION:
    case EXCEPTION_FLT_OVERFLOW:
    case EXCEPTION_FLT_UNDERFLOW:
    case EXCEPTION_FLT_INEXACT_RESULT:
    case EXCEPTION_FLT_DENORMAL_OPERAND:
    case EXCEPTION_FLT_STACK_CHECK:
        *kind = FAULT_KIND_FPE;
        return true;
    default:
        return false;
    }
}

// The program counter of the faulting instruction, from the context record.
uint64 readPc(const CONTEXT* context)
{
    if (context == NULL)
    {
        return 0;
    }
#if defined(_M_X64) || defined(__x86_64__)
    return (uint64)context->Rip;
#elif defined(_M_ARM64) || defined(__aarch64__)
    return (uint64)context->Pc;
#elif defined(_M_IX86) || defined(__i386__)
    return (uint64)context->Eip;
#else
    return 0;
#endif
}

#if defined(_M_X64) || defined(__x86_64__) || defined(_M_ARM64) || defined(__aarch64__)
#define XSTL_FAULT_REGISTERS 1

// The field of the context record that holds general register n, numbered as
// the DWARF mapping of the CPU. Returns NULL for a number the CPU does not have.
DWORD64* registerSlot(CONTEXT* context, uint32 n)
{
#if defined(_M_X64) || defined(__x86_64__)
    switch (n)
    {
    case 0: return &context->Rax;
    case 1: return &context->Rdx;
    case 2: return &context->Rcx;
    case 3: return &context->Rbx;
    case 4: return &context->Rsi;
    case 5: return &context->Rdi;
    case 6: return &context->Rbp;
    case 7: return &context->Rsp;
    case 8: return &context->R8;
    case 9: return &context->R9;
    case 10: return &context->R10;
    case 11: return &context->R11;
    case 12: return &context->R12;
    case 13: return &context->R13;
    case 14: return &context->R14;
    case 15: return &context->R15;
    case 16: return &context->Rip;
    default: return NULL;
    }
#else
    if (n <= 30)
    {
        return &context->X[n];
    }
    if (n == 31)
    {
        return &context->Sp;
    }
    return NULL;
#endif
}

// Writes the program counter of the context record.
void writePc(CONTEXT* context, uint64 pc)
{
#if defined(_M_X64) || defined(__x86_64__)
    context->Rip = pc;
#else
    context->Pc = pc;
#endif
}

#endif // XSTL_FAULT_REGISTERS

/*
 * The filter. A fault goes to the callback: when the callback repairs it the
 * faulting instruction runs again (EXCEPTION_CONTINUE_EXECUTION), otherwise the
 * search continues and the process ends as for any unhandled exception. Other
 * exceptions go to the filter that was installed before, or the search
 * continues when there was none.
 */
LONG WINAPI faultFilter(EXCEPTION_POINTERS* info)
{
    if (info == NULL || info->ExceptionRecord == NULL)
    {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const EXCEPTION_RECORD* record = info->ExceptionRecord;
    uint8 kind = FAULT_KIND_SEGV;
    FaultHandler handler = g_handler;
    if (!kindForException(record->ExceptionCode, &kind) || handler == NULL)
    {
        if (g_previousFilter != NULL)
        {
            return g_previousFilter(info);
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }

    sFault fault;
    fault.signo = g_linuxSigno[kind];
    fault.kind = kind;
    fault.pc = readPc(info->ContextRecord);
    // The data address is the second parameter of the two memory faults
    fault.address = 0;
    if ((record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
         record->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
        record->NumberParameters >= 2)
    {
        fault.address = (uint64)record->ExceptionInformation[1];
    }
    fault.code = (uint32)record->ExceptionCode;
    fault.context = info->ContextRecord;
    if (g_inCallback)
    {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    g_inCallback = true;
    const bool repaired = handler(fault, g_context);
    g_inCallback = false;
    return repaired ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

int32 cFaultCatcher::install(FaultHandler handler, void* context)
{
    if (handler == NULL)
    {
        return -EINVAL;
    }
    // The first install saves the filter it replaces; a later one replaces our own.
    LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(faultFilter);
    if (!g_installed)
    {
        g_previousFilter = previous;
        g_installed = true;
    }
    g_context = context;
    g_handler = handler;
    return 0;
}

int32 cFaultCatcher::getPc(const sFault& fault, uint64* pc)
{
#if defined(XSTL_FAULT_REGISTERS)
    if (pc == NULL || fault.context == NULL)
    {
        return -EINVAL;
    }
    *pc = readPc(static_cast<const CONTEXT*>(fault.context));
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
    writePc(static_cast<CONTEXT*>(fault.context), pc);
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
    DWORD64* slot = registerSlot(static_cast<CONTEXT*>(fault.context), n);
    if (slot == NULL)
    {
        return -EINVAL;
    }
    *value = (uint64)*slot;
    return 0;
#else
    (void)fault;
    (void)n;
    (void)value;
    return -ENOSYS;
#endif
}

int32 cFaultCatcher::installOnThisThread()
{
    // The filter is process-wide, so there is nothing per thread to set up.
    return 0;
}

void cFaultCatcher::uninstall()
{
    g_handler = NULL;
    g_context = NULL;
    if (g_installed)
    {
        SetUnhandledExceptionFilter(g_previousFilter);
        g_previousFilter = NULL;
        g_installed = false;
    }
}

#endif // XSTL_WINDOWS
