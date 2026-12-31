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
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif

#include "xStl/types.h"
#include "xStl/os/unixOS/posixSignals.h"

#if defined(XSTL_LINUX)

namespace {

/*
 * The per-thread state: the registered word and the last delivery record.
 * The handler reads it, so it must exist without allocation in the handler.
 */
struct sThreadState
{
    volatile uint64* pendingWord;               ///< Registered word, NULL for the fallback.
    cPosixSignals::sDelivery last;              ///< The last catcher delivery.
};

#if defined(__linux__)

/*
 * On Linux the state is a plain thread-local with a constant (zero)
 * initializer. The model is initial-exec, so every access is a fixed
 * %fs-relative load with no call into the dynamic loader, which the handler
 * must not make.
 */
#if defined(__GNUC__)
#define POSIXSIGNALS_TLS __attribute__((tls_model("initial-exec")))
#else
#define POSIXSIGNALS_TLS
#endif

__thread sThreadState t_state POSIXSIGNALS_TLS;

#else

/*
 * On macOS a first __thread access can allocate, which is not safe in a
 * handler. The state is a pthread key instead. The key is created once, and
 * the state of each thread is calloc'd by callerState() on the first call
 * from that thread (never in the handler) and freed when the thread exits.
 */
pthread_key_t g_stateKey;
pthread_once_t g_stateOnce = PTHREAD_ONCE_INIT;

void freeState(void* state)
{
    free(state);
}

void createStateKey()
{
    pthread_key_create(&g_stateKey, freeState);
}

#endif

// Used by threads that never registered a word. Only atomic or-stores touch it.
volatile uint64 g_fallbackWord = 0;

// Makes sure the per-thread state key exists before any handler can run.
void initState()
{
#if !defined(__linux__)
    pthread_once(&g_stateOnce, createStateKey);
#endif
}

/*
 * The state for the handler. Returns NULL when the calling thread has none
 * (macOS only). Does not allocate.
 */
sThreadState* handlerState()
{
#if defined(__linux__)
    return &t_state;
#else
    return static_cast<sThreadState*>(pthread_getspecific(g_stateKey));
#endif
}

/*
 * The state for the calling thread, created on the first call. Not for the
 * handler. Returns NULL only when the allocation fails (macOS only).
 */
sThreadState* callerState()
{
#if defined(__linux__)
    return &t_state;
#else
    initState();
    sThreadState* state = static_cast<sThreadState*>(pthread_getspecific(g_stateKey));
    if (state == NULL)
    {
        state = static_cast<sThreadState*>(calloc(1, sizeof(sThreadState)));
        if (state != NULL && pthread_setspecific(g_stateKey, state) != 0)
        {
            free(state);
            state = NULL;
        }
    }
    return state;
#endif
}

/*
 * Convert the bit set (bit n-1 is signal n) to a sigset_t and back. This
 * avoids depending on the layout of the C library's sigset_t.
 */
void bitsToSet(uint64 bits, sigset_t* set)
{
    sigemptyset(set);
    for (int n = 1; n <= cPosixSignals::MAX_SIGNAL; n++)
    {
        if ((bits & ((uint64)1 << (n - 1))) != 0)
        {
            sigaddset(set, n);
        }
    }
}

uint64 setToBits(const sigset_t* set)
{
    uint64 bits = 0;
    for (int n = 1; n <= cPosixSignals::MAX_SIGNAL; n++)
    {
        if (sigismember(set, n) == 1)
        {
            bits |= (uint64)1 << (n - 1);
        }
    }
    return bits;
}

} // namespace

/*
 * The catcher. It runs on any thread the kernel picks for the signal. It calls
 * only async-signal-safe operations: it reads and writes its own thread-local
 * slot (or, on macOS, reads it through pthread_getspecific), calls errno's
 * accessor, and does one atomic or on a 64-bit word. It never allocates,
 * locks, throws or calls into the C library otherwise.
 *
 * The record is written before the bit is set, so an owner that sees the bit
 * also sees the record. A full sa_mask keeps two catchers from nesting on one
 * thread, so the record is never written by two handlers at once.
 */
static void catcherHandler(int signo, siginfo_t* info, void* context)
{
    (void)context;
    int savedErrno = errno;

    if (signo >= 1 && signo <= cPosixSignals::MAX_SIGNAL)
    {
        volatile uint64* word = &g_fallbackWord;
        sThreadState* state = handlerState();
        if (state != NULL)
        {
            cPosixSignals::sDelivery* last = &state->last;
            last->signo = signo;
            last->code = (info != NULL) ? info->si_code : 0;
            last->pid = (info != NULL) ? (int32)info->si_pid : 0;
            last->uid = (info != NULL) ? (uint32)info->si_uid : 0;
            last->value = (info != NULL)
                              ? (int64)(intptr_t)info->si_value.sival_ptr
                              : 0;
            last->count += 1;
            if (state->pendingWord != NULL)
            {
                word = state->pendingWord;
            }
        }
        uint64 bit = (uint64)1 << (signo - 1);
        __atomic_fetch_or(word, bit, __ATOMIC_RELEASE);
    }

    errno = savedErrno;
}

int32 cPosixSignals::installCatcher(int32 signo, uint32 flags)
{
    if (signo < 1 || signo > MAX_SIGNAL)
    {
        return -EINVAL;
    }
    // Synchronous faults belong to cFaultCatcher, which owns their dispositions
    if (signo == SIGSEGV || signo == SIGBUS || signo == SIGILL || signo == SIGFPE)
    {
        return -EINVAL;
    }
    initState();
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = catcherHandler;
    sigfillset(&action.sa_mask);
    action.sa_flags = SA_SIGINFO;
    if ((flags & FLAG_RESTART) != 0)
    {
        action.sa_flags |= SA_RESTART;
    }
    if (sigaction(signo, &action, NULL) != 0)
    {
        return -errno;
    }
    return 0;
}

int32 cPosixSignals::registerPendingWord(volatile uint64* word)
{
    if (word != NULL && (((uintptr_t)word) & 7) != 0)
    {
        return -EINVAL;
    }
    sThreadState* state = callerState();
    if (state == NULL)
    {
        return -ENOMEM;
    }
    state->pendingWord = word;
    return 0;
}

void cPosixSignals::lastDelivery(sDelivery* out)
{
    memset(out, 0, sizeof(*out));
    sThreadState* state = callerState();
    if (state != NULL)
    {
        *out = state->last;
    }
}

int32 cPosixSignals::getMask(uint64* mask)
{
    sigset_t set;
    int rc = pthread_sigmask(SIG_BLOCK, NULL, &set);
    if (rc != 0)
    {
        return -rc;
    }
    *mask = setToBits(&set);
    return 0;
}

int32 cPosixSignals::setMask(int32 how, uint64 bits)
{
    int hostHow;
    switch (how)
    {
    case MASK_BLOCK:
        hostHow = SIG_BLOCK;
        break;
    case MASK_UNBLOCK:
        hostHow = SIG_UNBLOCK;
        break;
    case MASK_SETMASK:
        hostHow = SIG_SETMASK;
        break;
    default:
        return -EINVAL;
    }
    sigset_t set;
    bitsToSet(bits, &set);
    int rc = pthread_sigmask(hostHow, &set, NULL);
    return (rc == 0) ? 0 : -rc;
}

int32 cPosixSignals::getPending(uint64* pending)
{
    sigset_t set;
    if (sigpending(&set) != 0)
    {
        return -errno;
    }
    *pending = setToBits(&set);
    return 0;
}

#if defined(__linux__)

int32 cPosixSignals::sendToThread(int32 tid, int32 signo)
{
    long rc = syscall(SYS_tgkill, (long)getpid(), (long)tid, (long)signo);
    if (rc != 0)
    {
        return -errno;
    }
    return 0;
}

#endif // __linux__

int32 cPosixSignals::sendToThreadHandle(uint64 handle, int32 signo)
{
    int rc = pthread_kill((pthread_t)(uintptr_t)handle, signo);
    return (rc == 0) ? 0 : -rc;
}

#endif // XSTL_LINUX
