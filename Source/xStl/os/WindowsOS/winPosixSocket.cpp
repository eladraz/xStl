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

// Only Windows operating system or Windows CE can compile with this API
#if defined(WIN32) || defined(_WIN32_WCE)

#include "xStl/types.h"
#include "xStl/except/trace.h"
#include "xStl/except/exception.h"
#include "xStl/os/posixSocket.h"

#define POSIX_SOCKET_UNSUPPORTED() XSTL_THROW(cException, EXCEPTION_FAILED)

int64 cPosixSocket::socket(int domain, int type, int protocol)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::socketPair(int domain, int type, int protocol, int fds[2])
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::bind(int fd, const void* address, uint32 length)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::listen(int fd, int backlog)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::accept(int fd, void* address, uint32* length, int flags)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::connect(int fd, const void* address, uint32 length)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::getSockName(int fd, void* address, uint32* length)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::getPeerName(int fd, void* address, uint32* length)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::sendTo(int fd, const void* buffer, uint64 length, int flags, const void* address,
                           uint32 addressLength, bool noSigPipe)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::recvFrom(int fd, void* buffer, uint64 length, int flags, void* address, uint32* addressLength)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::sendMsg(int fd, const cPosixMsg* message, int flags, bool noSigPipe)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::recvMsg(int fd, cPosixMsg* message, int flags)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::setSockOpt(int fd, int level, int name, const void* value, uint32 length)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::getSockOpt(int fd, int level, int name, void* value, uint32* length)
{
    POSIX_SOCKET_UNSUPPORTED();
}

int64 cPosixSocket::shutdown(int fd, int how)
{
    POSIX_SOCKET_UNSUPPORTED();
}

#endif // defined(WIN32) || defined(_WIN32_WCE)
