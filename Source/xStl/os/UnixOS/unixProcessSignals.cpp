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
#include <signal.h>
#include <stdint.h>
#include <string.h>

#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/exceptions.h"
#include "xStl/except/exception.h"
#include "xStl/os/poller.h"
#include "xStl/os/posixProcess.h"
#include "xStl/os/processSignals.h"

namespace {

/*
 * The state the catcher reads. It is set before any sigaction call, so a
 * signal that arrives during catchRequests() sees a consistent pair.
 */
volatile uint32* g_pending = NULL;
cPoller* volatile g_poller = NULL;

// The requests this class has installed catchers for (a cProcessSignals bit set).
uint32 g_installed = 0;

/* The request for a signal, or 0 when this class does not catch it. */
uint32 requestForSignal(int signo)
{
    switch (signo)
    {
    case SIGINT:
        return cProcessSignals::REQUEST_INTERRUPT;
    case SIGTERM:
        return cProcessSignals::REQUEST_TERMINATE;
    case SIGHUP:
        return cProcessSignals::REQUEST_HANGUP;
    default:
        return 0;
    }
}

/* The signal for a single request bit. */
int signalForRequest(uint32 request)
{
    switch (request)
    {
    case cProcessSignals::REQUEST_INTERRUPT:
        return SIGINT;
    case cProcessSignals::REQUEST_TERMINATE:
        return SIGTERM;
    default:
        return SIGHUP;
    }
}

/*
 * The catcher. It runs on any thread the kernel picks. It calls only
 * async-signal-safe operations: an atomic or on the word, and the poller's
 * wakeup (one write). It never allocates, locks or throws. errno is saved and
 * restored so an interrupted system call keeps its error.
 */
void catcher(int signo)
{
    int savedErrno = errno;
    uint32 request = requestForSignal(signo);
    volatile uint32* pending = g_pending;
    if (request != 0 && pending != NULL)
    {
        __atomic_fetch_or(pending, request, __ATOMIC_RELEASE);
        cPoller* poller = g_poller;
        if (poller != NULL)
        {
            poller->wakeup();
        }
    }
    errno = savedErrno;
}

/* Put the default disposition back on each signal of 'requests'. */
void restoreRequests(uint32 requests)
{
    for (uint32 bit = cProcessSignals::REQUEST_INTERRUPT; bit <= cProcessSignals::REQUEST_HANGUP; bit <<= 1)
    {
        if ((requests & bit) != 0)
        {
            cPosixProcess::setDisposition(signalForRequest(bit), cPosixProcess::DISPOSITION_DEFAULT);
        }
    }
}

/* Install the catcher for one signal, without SA_RESTART and with every signal blocked while it runs. */
int installRequest(uint32 request)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = catcher;
    sigfillset(&action.sa_mask);
    action.sa_flags = 0;
    if (sigaction(signalForRequest(request), &action, NULL) != 0)
    {
        return -1;
    }
    return 0;
}

} // namespace

void cProcessSignals::catchRequests(volatile uint32* pending, uint32 requests, cPoller* poller)
{
    if (pending == NULL || (((uintptr_t)pending) & 3) != 0)
    {
        XSTL_THROW(cException, XSTL_STRING("processSignals: the pending word must be a 4-byte aligned pointer"));
    }
    uint32 wanted = requests & (REQUEST_INTERRUPT | REQUEST_TERMINATE | REQUEST_HANGUP);

    g_pending = pending;
    g_poller = poller;
    restoreRequests(g_installed & ~wanted);
    g_installed &= wanted;

    for (uint32 bit = REQUEST_INTERRUPT; bit <= REQUEST_HANGUP; bit <<= 1)
    {
        if ((wanted & bit) != 0 && (g_installed & bit) == 0)
        {
            if (installRequest(bit) != 0)
            {
                restoreRequests(g_installed);
                g_installed = 0;
                g_pending = NULL;
                g_poller = NULL;
                XSTL_THROW(cException, XSTL_STRING("processSignals: cannot install a signal catcher"));
            }
            g_installed |= bit;
        }
    }
}

void cProcessSignals::releaseRequests()
{
    restoreRequests(g_installed);
    g_installed = 0;
    g_pending = NULL;
    g_poller = NULL;
}

void cProcessSignals::ignoreBrokenPipe()
{
    if (cPosixProcess::setDisposition(SIGPIPE, cPosixProcess::DISPOSITION_IGNORE) != 0)
    {
        XSTL_THROW(cException, XSTL_STRING("processSignals: cannot ignore SIGPIPE"));
    }
}
