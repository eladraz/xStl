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

// System headers come before xStl/types.h ('uint' macro clash)
#include <poll.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/os/poller.h"

#if defined(XSTL_LINUX)

namespace {

const uint32 KNOWN_INTEREST = cPoller::INTEREST_READ | cPoller::INTEREST_WRITE;

// Throw when the interest has bits that are not known
void checkInterest(uint32 interest)
{
    if ((interest & ~KNOWN_INTEREST) != 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: unknown interest bits"));
    }
}

// Non-blocking and close-on-exec for a wake-up pipe end; false on failure
bool preparePipeEnd(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    int fdFlags = fcntl(fd, F_GETFD);
    if (flags < 0 || fdFlags < 0)
    {
        return false;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 &&
           fcntl(fd, F_SETFD, fdFlags | FD_CLOEXEC) == 0;
}

// Translate poll(2) revents into cPoller::READY_* bits
uint32 readyEvents(short revents)
{
    uint32 events = 0;
    if (revents & (POLLIN | POLLPRI))
    {
        events |= cPoller::READY_READ;
    }
    if (revents & POLLOUT)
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
    : m_wakeRead(-1), m_wakeWrite(-1)
{
    int fds[2];
    if (pipe(fds) != 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: cannot create the wake-up pipe"));
    }
    m_wakeRead = fds[0];
    m_wakeWrite = fds[1];
    if (!preparePipeEnd(m_wakeRead) || !preparePipeEnd(m_wakeWrite))
    {
        ::close(m_wakeRead);
        ::close(m_wakeWrite);
        m_wakeRead = -1;
        m_wakeWrite = -1;
        XSTL_THROW(cException, XSTL_STRING("poller: cannot set up the wake-up pipe"));
    }
}

cPoller::~cPoller()
{
    ::close(m_wakeRead);
    ::close(m_wakeWrite);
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

int cPoller::findDescriptor(int fd) const
{
    for (uint32 i = 0; i < m_entries.getSize(); i++)
    {
        if (m_entries[i].fd == fd)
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
    const int fd = (int)socket.getHandler();
    if (findSocket(&socket) >= 0 || findDescriptor(fd) >= 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: socket is already registered"));
    }
    cEntry entry;
    entry.socket = &socket;
    entry.fd = fd;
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

#if defined(XSTL_HAS_POLL_DESCRIPTORS)

void cPoller::addDescriptor(int fd, uint32 interest, void* context)
{
    checkInterest(interest);
    if (fd < 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: negative file descriptor"));
    }
    if (findDescriptor(fd) >= 0)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: descriptor is already registered"));
    }
    cEntry entry;
    entry.socket = NULL;
    entry.fd = fd;
    entry.interest = interest;
    entry.context = context;
    m_entries.append(entry);
}

void cPoller::modifyDescriptor(int fd, uint32 interest)
{
    checkInterest(interest);
    int index = findDescriptor(fd);
    if (index < 0 || m_entries[(uint32)index].socket != NULL)
    {
        XSTL_THROW(cException, XSTL_STRING("poller: descriptor is not registered"));
    }
    m_entries[(uint32)index].interest = interest;
}

bool cPoller::removeDescriptor(int fd)
{
    int index = findDescriptor(fd);
    if (index < 0 || m_entries[(uint32)index].socket != NULL)
    {
        return false;
    }
    m_entries.remove((uint32)index, 1);
    return true;
}

#endif // XSTL_HAS_POLL_DESCRIPTORS

uint32 cPoller::getCount() const
{
    return m_entries.getSize();
}

cPoller::WaitStatus cPoller::wait(int32 timeoutMs, cArray<cPollerReady>& ready)
{
    ready.changeSize(0);

    // Index 0 is the wake-up pipe; entry i is at index i + 1
    const uint32 count = m_entries.getSize();
    cArray<struct pollfd> fds;
    fds.changeSize(count + 1);
    fds[0].fd = m_wakeRead;
    fds[0].events = POLLIN;
    fds[0].revents = 0;
    for (uint32 i = 0; i < count; i++)
    {
        const cEntry& entry = m_entries[i];
        short events = 0;
        if (entry.interest & INTEREST_READ)
        {
            events |= POLLIN;
        }
        if (entry.interest & INTEREST_WRITE)
        {
            events |= POLLOUT;
        }
        fds[i + 1].fd = entry.fd;
        fds[i + 1].events = events;
        fds[i + 1].revents = 0;
    }

    int result = ::poll(fds.getBuffer(), (nfds_t)(count + 1),
                        timeoutMs < 0 ? -1 : timeoutMs);
    if (result < 0)
    {
        if (errno == EINTR)
        {
            return RESULT_INTERRUPTED;
        }
        XSTL_THROW(cException, XSTL_STRING("poller: poll failed"));
    }

    // Drain the wake-up pipe; any byte in it is a wakeup() call
    bool woken = false;
    if (fds[0].revents != 0)
    {
        char drain[64];
        for (;;)
        {
            ssize_t got = ::read(m_wakeRead, drain, sizeof(drain));
            if (got > 0)
            {
                woken = true;
            } else if (got < 0 && errno == EINTR)
            {
                continue;
            } else
            {
                break;
            }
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
            item.descriptor = m_entries[i].fd;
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
    const char byte = 1;
    // EAGAIN means that a wake-up is already pending, which is enough
    (void)::write(m_wakeWrite, &byte, 1);
}

#endif // XSTL_LINUX
