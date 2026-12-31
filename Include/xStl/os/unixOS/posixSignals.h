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

#ifndef __TBA_STL_OS_UNIXOS_POSIXSIGNALS_H
#define __TBA_STL_OS_UNIXOS_POSIXSIGNALS_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file posixSignals.h
 * @brief Signal catchers that only set bits, per-thread signal masks and
 *    pending sets (cPosixSignals). Unix only; Linux and macOS.
 *
 * @details A catcher installed with installCatcher() is an async-signal-safe
 *    handler. It does nothing but record the delivery in a per-thread slot and
 *    set one bit of a 64-bit word with an atomic or. The word is the one the
 *    calling thread registered with registerPendingWord(); a thread that never
 *    registered sets a process-wide fallback word. Signal n sets bit n-1. The
 *    owner of the word polls it at its own safe points, or waits on a
 *    cProcessSignals poller wake-up.
 *
 *    Standard signals are not queued. Two deliveries of one signal while it is
 *    blocked coalesce into one pending bit, and the handler runs once. On
 *    Linux the kernel queues real-time signals, so the handler runs once per
 *    instance, but the word still gets one bit.
 *
 *    The install and mask functions return 0 or -errno and never throw.
 *
 *    Signal numbers: 1 to 64 on Linux, 1 to 31 on macOS (NSIG is 32 there, and
 *    there are no real-time signals). Other numbers give -EINVAL. Bits above
 *    the last valid signal in a set are ignored.
 *
 *    Signal ownership is split three ways. Requests from outside (SIGINT,
 *    SIGTERM, SIGHUP) go to cProcessSignals. Asynchronous signals that only
 *    set bits go to this class. Synchronous faults (SIGSEGV, SIGBUS, SIGILL,
 *    SIGFPE) belong to cFaultCatcher, which runs a callback in the faulting
 *    context and may resume it; installCatcher() returns -EINVAL for them, so
 *    a bit-setting catcher cannot re-fault forever on the instruction that
 *    raised the signal.
 *
 *    Per-thread state on macOS: the thread-local slot is a pthread key, not a
 *    __thread variable, because a first __thread access can allocate and the
 *    handler must not. The key is read with pthread_getspecific in the handler,
 *    which is safe in practice on Darwin but is not guaranteed by POSIX. The
 *    slot is created by the first registerPendingWord() or lastDelivery() on a
 *    thread. A handler on a thread without a slot sets the fallback word and
 *    writes no record.
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/os/osdef.h"

#if defined(XSTL_LINUX)

/**
 * @brief Static operations on signals, the per-thread masks and pending
 *    sets, and the per-thread record of the last catcher delivery.
 *
 * @details Signal sets are 64-bit words: bit n-1 stands for signal n. Bits
 *    past the last valid signal of the platform are ignored by setMask().
 */
class cPosixSignals
{
public:
    /// The highest signal number this platform accepts.
#if defined(__linux__)
    enum { MAX_SIGNAL = 64 };
#else
    enum { MAX_SIGNAL = 31 };
#endif

    /// Flags for installCatcher().
    enum {
        /// Set SA_RESTART. Without it a blocked read returns -EINTR.
        FLAG_RESTART = 1
    };

    /// How setMask() combines its set with the current mask.
    enum {
        MASK_BLOCK = 0,     ///< Add the bits to the mask (SIG_BLOCK).
        MASK_UNBLOCK = 1,   ///< Remove the bits from the mask (SIG_UNBLOCK).
        MASK_SETMASK = 2    ///< Replace the mask (SIG_SETMASK).
    };

    /**
     * @brief The record of the last catcher delivery on the calling thread.
     *
     * @details Written by the handler on the thread that received the signal
     *    and read by that thread. A handler blocks every signal while it runs,
     *    so two handlers never write the record at once on one thread.
     */
    struct sDelivery
    {
        int32 signo;    ///< The signal, or 0 when no delivery was recorded.
        int32 code;     ///< si_code (SI_TKILL for tgkill on Linux).
        int32 pid;      ///< si_pid, the sender's pid.
        uint32 uid;     ///< si_uid, the sender's real uid.
        int64 value;    ///< si_value as 64 bits (sival_ptr; 0 for kill).
        uint32 count;   ///< Catcher runs on this thread since it started.
    };

    /**
     * @brief Install the catcher for a signal, replacing any disposition.
     *
     * @details The handler is process-wide for the signal. The flags are
     *    FLAG_RESTART or 0. SA_SIGINFO is always set, and the handler's mask
     *    blocks every signal while it runs.
     *
     * @return 0, -EINVAL for a number outside 1 to MAX_SIGNAL or for
     *    SIGSEGV, SIGBUS, SIGILL and SIGFPE (see the ownership note above),
     *    or another -errno. A rejected call leaves the disposition unchanged.
     */
    static int32 installCatcher(int32 signo, uint32 flags);

    /**
     * @brief Register the word that the calling thread's catcher deliveries
     *    set bits in. NULL unregisters it, so deliveries go to the fallback.
     *
     * @details The word must be 8-byte aligned and must stay valid while the
     *    thread can still receive a catcher signal.
     *
     * @return 0, or -EINVAL for a misaligned word.
     */
    static int32 registerPendingWord(volatile uint64* word);

    /**
     * @brief Copy the record of the last catcher delivery on the calling
     *    thread into out. Its signo is 0 when there was none.
     */
    static void lastDelivery(sDelivery* out);

    /**
     * @brief Read the calling thread's signal mask.
     *
     * @return 0 or -errno.
     */
    static int32 getMask(uint64* mask);

    /**
     * @brief Change the calling thread's signal mask (pthread_sigmask).
     *
     * @param how MASK_BLOCK, MASK_UNBLOCK or MASK_SETMASK. Other values give
     *    -EINVAL.
     * @param bits The signal set (bit n-1 is signal n). SIGKILL and SIGSTOP
     *    are never blocked and are ignored in the set.
     *
     * @return 0 or -errno. Pending unblocked signals are delivered before
     *    MASK_UNBLOCK returns.
     */
    static int32 setMask(int32 how, uint64 bits);

    /**
     * @brief The calling thread's pending signals (sigpending), in the same
     *    layout as the mask.
     *
     * @return 0 or -errno.
     */
    static int32 getPending(uint64* pending);

#if defined(__linux__)
    /**
     * @brief Send a signal to a thread of this process (tgkill). Linux only.
     *
     * @param tid The kernel tid of the target thread (cThread::getId()).
     * @param signo The signal, or 0 to only check the target exists.
     *
     * @return 0, or -errno (-ESRCH when no thread has this tid).
     */
    static int32 sendToThread(int32 tid, int32 signo);
#endif

    /**
     * @brief Send a signal to a thread of this process by its pthread handle
     *    (pthread_kill). Available on Linux and macOS.
     *
     * @details This is not a liveness test. The handle must be that of a
     *    thread that has not been joined or detached. A thread that has exited
     *    but is not yet joined still has its handle: on Linux the call then
     *    returns 0 and the signal is dropped, and on macOS it may return
     *    -ESRCH. That result is platform dependent, so the caller must not rely
     *    on it. A handle whose thread has been joined or detached is undefined:
     *    the caller serialises the call against the join or detach of the
     *    target, for example under the lock that owns the handle. -ENOTSUP is
     *    not a documented result of pthread_kill on either platform and is not
     *    returned here.
     *
     * @param handle The pthread_t of the target, carried as an integer.
     * @param signo The signal, or 0 to only check the thread.
     *
     * @return 0, -ESRCH when no thread has the handle (or, on macOS, an exited
     *    one), or -EINVAL for a signal number the platform does not have.
     */
    static int32 sendToThreadHandle(uint64 handle, int32 signo);
};

#endif // XSTL_LINUX

/** @} */
#endif // __TBA_STL_OS_UNIXOS_POSIXSIGNALS_H
