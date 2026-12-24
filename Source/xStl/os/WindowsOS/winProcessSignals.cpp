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

#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/exceptions.h"
#include "xStl/except/exception.h"
#include "xStl/os/poller.h"
#include "xStl/os/processSignals.h"

namespace {

/*
 * The state the console handler reads. The handler runs on a system thread
 * and sees the values that catchRequests() stored before it registered.
 */
volatile uint32* g_pending = NULL;
cPoller* volatile g_poller = NULL;

// The requests this class has registered for (a cProcessSignals bit set).
volatile uint32 g_installed = 0;

/*
 * The console control handler. It sets the bits of the requests that are
 * caught and returns TRUE for them; any other event goes to the next handler.
 * It calls only InterlockedOr and the poller's wakeup.
 */
BOOL WINAPI consoleHandler(DWORD ctrlType)
{
    uint32 request = 0;
    switch (ctrlType)
    {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        request = cProcessSignals::REQUEST_INTERRUPT;
        break;
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        request = cProcessSignals::REQUEST_TERMINATE;
        break;
    default:
        return FALSE;
    }
    if ((request & g_installed) == 0 || g_pending == NULL)
    {
        return FALSE;
    }
    InterlockedOr((volatile LONG*)g_pending, (LONG)request);
    cPoller* poller = g_poller;
    if (poller != NULL)
    {
        poller->wakeup();
    }
    return TRUE;
}

} // namespace

void cProcessSignals::catchRequests(volatile uint32* pending, uint32 requests, cPoller* poller)
{
    if (pending == NULL || (((size_t)pending) & 3) != 0)
    {
        XSTL_THROW(cException, XSTL_STRING("processSignals: the pending word must be a 4-byte aligned pointer"));
    }
    // HANGUP has no console event, so it is never caught here.
    uint32 wanted = requests & (REQUEST_INTERRUPT | REQUEST_TERMINATE);

    // A second call replaces the first registration: remove the old handler, then add it again.
    SetConsoleCtrlHandler(consoleHandler, FALSE);
    g_installed = 0;
    g_pending = pending;
    g_poller = poller;
    if (wanted == 0)
    {
        g_pending = NULL;
        g_poller = NULL;
        return;
    }
    g_installed = wanted;
    if (!SetConsoleCtrlHandler(consoleHandler, TRUE))
    {
        g_installed = 0;
        g_pending = NULL;
        g_poller = NULL;
        XSTL_THROW(cException, XSTL_STRING("processSignals: cannot install the console control handler"));
    }
}

void cProcessSignals::releaseRequests()
{
    SetConsoleCtrlHandler(consoleHandler, FALSE);
    g_installed = 0;
    g_pending = NULL;
    g_poller = NULL;
}

void cProcessSignals::ignoreBrokenPipe()
{
    // Windows has no SIGPIPE: a write to a closed pipe or socket reports an error.
}
