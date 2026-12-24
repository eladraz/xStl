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

#ifndef __TBA_STL_OS_POLLER_H
#define __TBA_STL_OS_POLLER_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file poller.h
 * @brief Wait on a set of sockets (and, on Unix, raw descriptors) with a
 *    timeout, and wake the wait from another thread or a signal handler.
 *
 * @details Each entry carries an opaque context pointer, so the caller maps a
 *    ready entry back to its own object without a lookup. wakeup() is
 *    thread-safe, and on Unix it is async-signal-safe.
 *
 *    The Unix implementation uses poll(2) with a pipe for the wake-up. The
 *    Windows implementation uses WSAPoll with a loopback TCP pair for the
 *    wake-up. WSAPoll reports a failed non-blocking connect only from Windows
 *    10 2004, so callers must not rely on that.
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/data/array.h"
#include "xStl/stream/socketStream.h"

#if defined(XSTL_LINUX)
    /** @brief Raw file descriptors can be registered (Unix only). */
    #define XSTL_HAS_POLL_DESCRIPTORS 1
#endif

/**
 * @brief One entry that is ready after cPoller::wait().
 */
struct cPollerReady
{
    void* context;          ///< The context given to add() (or addDescriptor()).
    cSocketStream* socket;  ///< The socket; NULL for a raw descriptor entry.
    int descriptor;         ///< The descriptor (Unix); -1 for a socket on Windows.
    uint32 events;          ///< cPoller::READY_* bits.
};

/**
 * @brief Waits on a set of sockets with a timeout.
 *
 * @details The poller does not own the registered sockets or descriptors: a
 *    caller removes an entry before it closes the socket. Hang-ups and errors
 *    also set READY_READ, so the next receive() reports them.
 */
class cPoller
{
public:
    /** @brief Interest bits for add() and modify(). */
    enum {
        INTEREST_READ = 1,
        INTEREST_WRITE = 2
    };

    /** @brief Readiness bits in cPollerReady::events. */
    enum {
        READY_READ = 1,
        READY_WRITE = 2,
        READY_HANGUP = 4,
        READY_ERROR = 8
    };

    /** @brief The result of wait(). */
    enum WaitStatus {
        RESULT_READY,         ///< At least one entry is ready (see the ready list).
        RESULT_TIMEOUT,       ///< Nothing happened before the timeout.
        RESULT_INTERRUPTED,   ///< A signal interrupted the wait (Unix EINTR).
        RESULT_WOKEN          ///< wakeup() was called and nothing else was ready.
    };

    /**
     * @brief Create an empty poller and its wake-up channel.
     *
     * @throws cException if the wake-up channel cannot be created.
     */
    cPoller();

    /** @brief Close the wake-up channel. Registered sockets stay open. */
    ~cPoller();

    /**
     * @brief Register an open socket.
     *
     * @param socket The socket to watch; it must stay open until removed.
     * @param interest INTEREST_READ and/or INTEREST_WRITE.
     * @param context Returned in cPollerReady::context.
     * @throws cException if the socket is not open, is already registered, or
     *    interest has unknown bits.
     */
    void add(cSocketStream& socket, uint32 interest, void* context = NULL);

    /**
     * @brief Change the interest of a registered socket.
     *
     * @throws cException if the socket is not registered or interest has
     *    unknown bits.
     */
    void modify(cSocketStream& socket, uint32 interest);

    /**
     * @brief Unregister a socket.
     *
     * @return True if it was registered.
     */
    bool remove(cSocketStream& socket);

#if defined(XSTL_HAS_POLL_DESCRIPTORS)
    /**
     * @brief Register a raw file descriptor (for example a pipe).
     *
     * @throws cException if fd is negative, already registered, or interest
     *    has unknown bits.
     */
    void addDescriptor(int fd, uint32 interest, void* context = NULL);

    /** @brief Change the interest of a registered descriptor (throws if unknown). */
    void modifyDescriptor(int fd, uint32 interest);

    /** @brief Unregister a descriptor; true if it was registered. */
    bool removeDescriptor(int fd);
#endif

    /** @brief The number of registered entries (the wake-up channel is not counted). */
    uint32 getCount() const;

    /**
     * @brief Wait until an entry is ready, the timeout ends, or a wake-up.
     *
     * @param timeoutMs Milliseconds to wait; -1 waits forever, 0 only polls.
     * @param ready Receives the ready entries (replaced).
     * @return RESULT_READY when 'ready' is not empty, RESULT_WOKEN, RESULT_TIMEOUT or
     *    RESULT_INTERRUPTED. A pending wake-up is consumed by a wait that also
     *    finds other entries ready.
     * @throws cException on a system error.
     */
    WaitStatus wait(int32 timeoutMs, cArray<cPollerReady>& ready);

    /**
     * @brief Wake a wait in progress, or the next one.
     *
     * @details Thread-safe; on Unix also async-signal-safe (one write(2)).
     *    Several calls before a wait coalesce into one wake-up.
     */
    void wakeup();

private:
    /** @brief One registered entry. */
    struct cEntry
    {
        cSocketStream* socket;  ///< NULL for a raw descriptor entry.
#if defined(XSTL_WINDOWS)
        SOCKET handle;          ///< The socket handle (socket entries only).
#else
        int fd;                 ///< The descriptor (the socket handle for socket entries).
#endif
        uint32 interest;
        void* context;
    };

    /** @brief The index of the entry for 'socket', or -1. */
    int findSocket(const cSocketStream* socket) const;

    /** @brief The index of the entry for 'fd', or -1. */
    int findDescriptor(int fd) const;

    /** @brief The registered entries. */
    cArray<cEntry> m_entries;

#if defined(XSTL_WINDOWS)
    SOCKET m_wakeRead;      ///< Read end of the wake-up loopback pair.
    SOCKET m_wakeWrite;     ///< Write end of the wake-up loopback pair.
#else
    int m_wakeRead;         ///< Read end of the wake-up pipe.
    int m_wakeWrite;        ///< Write end of the wake-up pipe.
#endif

    // A poller owns its wake-up channel
    cPoller(const cPoller& other);
    cPoller& operator = (const cPoller& other);
};

/** @} */
#endif // __TBA_STL_OS_POLLER_H
