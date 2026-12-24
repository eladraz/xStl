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

#ifndef __TBA_STL_OS_PROCESSSIGNALS_H
#define __TBA_STL_OS_PROCESSSIGNALS_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file processSignals.h
 * @brief Turn the process's interrupt, terminate and hangup requests into bits of a
 *    word that a loop polls, optionally waking a cPoller at the same time.
 *
 * @details The requests come from the console on Windows (Ctrl+C, Ctrl+Break, closing
 *    the console, logoff and shutdown) and from the POSIX signals SIGINT, SIGTERM and
 *    SIGHUP on Unix. Only the requests named in catchRequests() are caught; the others
 *    keep their existing behaviour. A caught request sets its bit (REQUEST_*) in the
 *    word with one atomic operation, and wakes the poller when one is given, so a
 *    wait in another thread returns at once.
 *
 *    The bits are not counted: two requests of one kind before the owner looks at the
 *    word give one bit. The owner clears the bits it has handled.
 *
 *    A process has one registration. A second call to catchRequests() replaces the
 *    first one. The word and the poller must stay valid until releaseRequests().
 *
 *    On Windows a request is handled on a system thread. Ctrl+Close, logoff and
 *    shutdown end the process once the handler returns, so the owner has only a short
 *    time to finish. REQUEST_HANGUP has no Windows source and never sets a bit there.
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/except/exception.h"

class cPoller;

/**
 * @brief Static operations for the process-wide interrupt, terminate and hangup
 *    requests.
 */
class cProcessSignals
{
public:
    /** @brief The requests; each one is a bit of the pending word. */
    enum {
        REQUEST_INTERRUPT = 1,  ///< SIGINT, or Ctrl+C and Ctrl+Break on Windows.
        REQUEST_TERMINATE = 2,  ///< SIGTERM, or Ctrl+Close, logoff and shutdown on Windows.
        REQUEST_HANGUP = 4      ///< SIGHUP on Unix; not available on Windows.
    };

    /**
     * @brief Catch the requests in 'requests' and set their bits in *pending.
     *
     * @details Each request set in 'requests' that has a source on this platform
     *    is caught. When 'poller' is not NULL, every caught request also calls
     *    poller->wakeup(). Unix: the handler does one atomic or and one wakeup, and
     *    the catchers are installed without SA_RESTART, so a poll returns EINTR.
     *    Calling it again replaces the earlier registration.
     *
     * @param pending The word the bits go to. It must be 4-byte aligned.
     * @param requests REQUEST_* bits to catch.
     * @param poller The poller to wake, or NULL.
     *
     * @throws cException if the platform refuses the registration.
     */
    static void catchRequests(volatile uint32* pending, uint32 requests, cPoller* poller = NULL);

    /**
     * @brief Restore the defaults of every request this class caught. Call it before
     *    the word or the poller is destroyed.
     */
    static void releaseRequests();

    /**
     * @brief Make a write to a closed pipe or socket fail with EPIPE instead of
     *    ending the process (Unix: SIGPIPE is ignored). Windows has no SIGPIPE, so
     *    this does nothing there.
     *
     * @throws cException if the disposition cannot be changed.
     */
    static void ignoreBrokenPipe();
};

/** @} */
#endif // __TBA_STL_OS_PROCESSSIGNALS_H
