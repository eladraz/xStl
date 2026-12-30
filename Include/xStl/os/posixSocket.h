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

/**
 * @file posixSocket.h
 *
 * Thin POSIX socket services: socket, socketpair, bind, listen, accept,
 * connect, names, send and receive (with message headers and ancillary
 * data), socket options and shutdown.
 *
 * Every function returns a value >= 0 on success or -errno on failure (the
 * host errno, unchanged). No function throws on an OS error.
 *
 * Addresses are byte blobs in the host's sockaddr layout: the caller passes
 * the address bytes and their length, and receives the address bytes and the
 * length in the same form. Ancillary data is the host's cmsghdr sequence.
 * socketpair and accept4 are Linux services. Darwin implements both with the
 * Linux SOCK_CLOEXEC and SOCK_NONBLOCK values (0x80000 and 0x800), applied with
 * fcntl(2) after the call. Other systems return -ENOSYS.
 *
 * Windows: every function throws cException(EXCEPTION_FAILED) (unsupported),
 * as cPosixFile does.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

#ifndef __TBA_STL_OS_POSIX_SOCKET_H
#define __TBA_STL_OS_POSIX_SOCKET_H

#include "xStl/types.h"
#include "xStl/os/posixFile.h"

/**
 * @brief The message header of sendmsg() and recvmsg(), in the host's
 *    terms: name is a sockaddr of nameLength bytes (or null), iov is the
 *    data vector, control is the ancillary data (or null).
 */
struct cPosixMsg
{
    void* name;
    uint32 nameLength;
    cPosixIoVec* iov;
    int iovCount;
    void* control;
    uint64 controlLength;
    int flags;
};

/**
 * @brief Static wrappers over the host socket calls.
 */
class cPosixSocket
{
public:
    /** @brief socket(2). Returns the new fd. */
    static int64 socket(int domain, int type, int protocol);

    /**
     * @brief socketpair(2) (Linux; Darwin with fcntl). Stores the two ends in
     *    fds on success. The SOCK_CLOEXEC and SOCK_NONBLOCK bits of 'type'
     *    apply to both ends.
     */
    static int64 socketPair(int domain, int type, int protocol, int fds[2]);

    /** @brief bind(2) to the sockaddr of 'length' bytes at 'address'. */
    static int64 bind(int fd, const void* address, uint32 length);

    /** @brief listen(2). */
    static int64 listen(int fd, int backlog);

    /**
     * @brief accept4(2) (Linux; Darwin with accept(2) and fcntl, not atomic).
     *    'address' and 'length' (in/out) may be null;
     *    'flags' are host SOCK_CLOEXEC and SOCK_NONBLOCK bits. Returns the new fd.
     */
    static int64 accept(int fd, void* address, uint32* length, int flags);

    /** @brief connect(2) to the sockaddr of 'length' bytes at 'address'. */
    static int64 connect(int fd, const void* address, uint32 length);

    /** @brief getsockname(2). 'length' is in and out. */
    static int64 getSockName(int fd, void* address, uint32* length);

    /** @brief getpeername(2). 'length' is in and out. */
    static int64 getPeerName(int fd, void* address, uint32* length);

    /**
     * @brief sendto(2). 'address' may be null (then 'addressLength' is 0).
     *    With 'noSigPipe', a send to a peer that has gone fails with -EPIPE
     *    and does not raise SIGPIPE (Linux MSG_NOSIGNAL; elsewhere the calling
     *    thread blocks SIGPIPE for the call and consumes the one it queued).
     */
    static int64 sendTo(int fd, const void* buffer, uint64 length, int flags,
                        const void* address, uint32 addressLength,
                        bool noSigPipe = false);

    /**
     * @brief recvfrom(2). 'address' may be null; 'addressLength' is in and
     *    out (when 'address' is not null).
     */
    static int64 recvFrom(int fd, void* buffer, uint64 length, int flags,
                          void* address, uint32* addressLength);

    /**
     * @brief sendmsg(2) with the header 'message' (name, iov, control).
     *    'noSigPipe' as in sendTo().
     */
    static int64 sendMsg(int fd, const cPosixMsg* message, int flags,
                         bool noSigPipe = false);

    /**
     * @brief recvmsg(2). On return 'message' holds the received name length,
     *    the control length and the flags of the message (MSG_CTRUNC, ...).
     */
    static int64 recvMsg(int fd, cPosixMsg* message, int flags);

    /** @brief setsockopt(2). */
    static int64 setSockOpt(int fd, int level, int name, const void* value,
                            uint32 length);

    /** @brief getsockopt(2). 'length' is in and out. */
    static int64 getSockOpt(int fd, int level, int name, void* value,
                            uint32* length);

    /** @brief shutdown(2) with SHUT_RD, SHUT_WR or SHUT_RDWR. */
    static int64 shutdown(int fd, int how);
};

#endif // __TBA_STL_OS_POSIX_SOCKET_H
