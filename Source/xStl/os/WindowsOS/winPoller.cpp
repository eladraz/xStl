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

// The precompiled header must be the first include (/Yu). Its first include is
// xStl/types.h, which includes winsock2.h before windows.h.
#include "xStl/xStlPrecompiled.h"

#include <string.h>

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/os/poller.h"

#if defined(XSTL_WINDOWS)

// WSAPoll and the POLL* event bits: Winsock 2 with _WIN32_WINNT >= 0x0600
#pragma comment(lib, "ws2_32.lib")

namespace {

const uint32 KNOWN_INTEREST = cPoller::INTEREST_READ | cPoller::INTEREST_WRITE;

// Attempts to build the loopback pair before giving up
const int PAIR_ATTEMPTS = 4;

// Throw when the interest has bits that are not known
void checkInterest(uint32 interest)
{
    if ((interest & ~KNOWN_INTEREST) != 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: unknown interest bits"));
    }
}

// A TCP socket that is not inherited by child processes; INVALID_SOCKET on failure
SOCKET openSocket()
{
    return WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0,
                      WSA_FLAG_NO_HANDLE_INHERIT);
}

// True when the two addresses are the same IPv4 address and port
bool sameEndpoint(const sockaddr_in& a, const sockaddr_in& b)
{
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

// One attempt at the wake-up pair: a listener on 127.0.0.1 with an ephemeral port,
// a connected client, and the accepted end. The accepted peer must be our client,
// so another local process that connects to the port first is refused.
bool tryLoopbackPair(SOCKET& readEnd, SOCKET& writeEnd)
{
    SOCKET listener = openSocket();
    if (listener == INVALID_SOCKET)
    {
        return false;
    }

    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    bool ok = bind(listener, (const sockaddr*)&addr, (int)sizeof(addr)) == 0 &&
              listen(listener, 1) == 0;
    int length = (int)sizeof(addr);
    ok = ok && getsockname(listener, (sockaddr*)&addr, &length) == 0;
    // Non-blocking accept: a missing connection fails here instead of blocking
    u_long nonBlocking = 1;
    ok = ok && ioctlsocket(listener, FIONBIO, &nonBlocking) == 0;

    SOCKET client = INVALID_SOCKET;
    SOCKET server = INVALID_SOCKET;
    if (ok)
    {
        client = openSocket();
        ok = client != INVALID_SOCKET &&
             connect(client, (const sockaddr*)&addr, (int)sizeof(addr)) == 0;
    }
    if (ok)
    {
        // The connection waits in the backlog, so the accept finds it at once
        server = accept(listener, NULL, NULL);
        ok = server != INVALID_SOCKET;
    }

    sockaddr_in clientName;
    sockaddr_in serverPeer;
    length = (int)sizeof(clientName);
    ok = ok && getsockname(client, (sockaddr*)&clientName, &length) == 0;
    length = (int)sizeof(serverPeer);
    ok = ok && getpeername(server, (sockaddr*)&serverPeer, &length) == 0;
    ok = ok && sameEndpoint(clientName, serverPeer);

    closesocket(listener);
    if (ok)
    {
        ok = ioctlsocket(client, FIONBIO, &nonBlocking) == 0 &&
             ioctlsocket(server, FIONBIO, &nonBlocking) == 0;
        // Only the poller's own sockets: keep the accepted end out of child processes
        ok = ok && SetHandleInformation((HANDLE)server, HANDLE_FLAG_INHERIT, 0);
    }
    if (ok)
    {
        readEnd = server;
        writeEnd = client;
        return true;
    }
    if (server != INVALID_SOCKET)
    {
        closesocket(server);
    }
    if (client != INVALID_SOCKET)
    {
        closesocket(client);
    }
    return false;
}

// Translate WSAPoll revents into cPoller::READY_* bits
uint32 readyEvents(SHORT revents)
{
    uint32 events = 0;
    if (revents & (POLLRDNORM | POLLRDBAND))
    {
        events |= cPoller::READY_READ;
    }
    if (revents & POLLWRNORM)
    {
        events |= cPoller::READY_WRITE;
    }
    if (revents & POLLHUP)
    {
        events |= cPoller::READY_HANGUP | cPoller::READY_READ;
    }
    if (revents & (POLLERR | POLLNVAL))
    {
        events |= cPoller::READY_ERROR | cPoller::READY_READ;
    }
    return events;
}

} // namespace

cPoller::cPoller()
    : m_wakeRead(INVALID_SOCKET), m_wakeWrite(INVALID_SOCKET)
{
    // Starts Winsock once for the process (a no-op after the first call)
    socketInitSingleton::GetHandle().init();
    bool created = false;
    for (int attempt = 0; !created && attempt < PAIR_ATTEMPTS; attempt++)
    {
        created = tryLoopbackPair(m_wakeRead, m_wakeWrite);
    }
    if (!created)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: cannot create the wake-up channel"));
    }
}

cPoller::~cPoller()
{
    closesocket(m_wakeRead);
    closesocket(m_wakeWrite);
}

int cPoller::findSocket(const cSocketStream* socket) const
{
    for (uint32 i = 0; i < m_entries.getSize(); i++)
    {
        if (m_entries[i].socket == socket)
        {
            return (int)i;
        }
    }
    return -1;
}

void cPoller::add(cSocketStream& socket, uint32 interest, void* context)
{
    checkInterest(interest);
    if (!socket.isOpen())
    {
        XSTL_THROW(cException, XSTL_STRING("poller: socket is not open"));
    }
    if (findSocket(&socket) >= 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: socket is already registered"));
    }
    cEntry entry;
    entry.socket = &socket;
    entry.handle = socket.getHandler();
    entry.interest = interest;
    entry.context = context;
    m_entries.append(entry);
}

void cPoller::modify(cSocketStream& socket, uint32 interest)
{
    checkInterest(interest);
    int index = findSocket(&socket);
    if (index < 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: socket is not registered"));
    }
    m_entries[(uint32)index].interest = interest;
}

bool cPoller::remove(cSocketStream& socket)
{
    int index = findSocket(&socket);
    if (index < 0)
    {
        return false;
    }
    m_entries.remove((uint32)index, 1);
    return true;
}

uint32 cPoller::getCount() const
{
    return m_entries.getSize();
}

cPoller::WaitStatus cPoller::wait(int32 timeoutMs, cArray<cPollerReady>& ready)
{
    ready.changeSize(0);

    // Index 0 is the wake-up socket; entry i is at index i + 1. The array is never
    // empty, which WSAPoll does not accept.
    const uint32 count = m_entries.getSize();
    cArray<WSAPOLLFD> fds;
    fds.changeSize(count + 1);
    fds[0].fd = m_wakeRead;
    fds[0].events = POLLRDNORM;
    fds[0].revents = 0;
    for (uint32 i = 0; i < count; i++)
    {
        const cEntry& entry = m_entries[i];
        // Only POLLRDNORM and POLLWRNORM: POLLPRI makes WSAPoll fail with WSAEINVAL
        SHORT events = 0;
        if (entry.interest & INTEREST_READ)
        {
            events = (SHORT)(events | POLLRDNORM);
        }
        if (entry.interest & INTEREST_WRITE)
        {
            events = (SHORT)(events | POLLWRNORM);
        }
        fds[i + 1].fd = entry.handle;
        fds[i + 1].events = events;
        fds[i + 1].revents = 0;
    }

    int result = WSAPoll(fds.getBuffer(), (ULONG)(count + 1),
                         timeoutMs < 0 ? -1 : timeoutMs);
    if (result == SOCKET_ERROR)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: WSAPoll failed"));
    }

    // Drain the wake-up socket; any byte in it is a wakeup() call
    bool woken = false;
    if (fds[0].revents != 0)
    {
        char drain[64];
        for (;;)
        {
            int got = recv(m_wakeRead, drain, (int)sizeof(drain), 0);
            if (got <= 0)
            {
                break;  // WSAEWOULDBLOCK: drained
            }
            woken = true;
        }
    }

    for (uint32 i = 0; i < count; i++)
    {
        const uint32 events = readyEvents(fds[i + 1].revents);
        if (events != 0)
        {
            cPollerReady item;
            item.context = m_entries[i].context;
            item.socket = m_entries[i].socket;
            item.descriptor = -1;
            item.events = events;
            ready.append(item);
        }
    }

    if (ready.getSize() > 0)
    {
        return RESULT_READY;
    }
    return woken ? RESULT_WOKEN : RESULT_TIMEOUT;
}

void cPoller::wakeup()
{
    // send() may be called from any thread. WSAEWOULDBLOCK means that a
    // wake-up is already pending, which is enough.
    const char byte = 1;
    (void)send(m_wakeWrite, &byte, 1, 0);
}

#endif // XSTL_WINDOWS
