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

// System headers come first: xStl/types.h defines the 'uint' macro.
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <string.h>
#include "xStl/data/array.h"
#include "xStl/os/posixSocket.h"

namespace {

// -errno on failure, the result otherwise (the host errno is read at once).
int64 socketResult(long long result)
{
    return (result < 0) ? -(int64)errno : (int64)result;
}

// Host iovecs for a cPosixMsg vector. False when the count is out of range.
bool hostIovecs(const cPosixIoVec* iov, int count, cArray<struct iovec>& host)
{
    if (count < 0 || count > cPosixFile::MAX_IOVECS)
        return false;
    struct iovec empty;
    memset(&empty, 0, sizeof(empty));
    host.changeSize(static_cast<uint>(count), empty);
    for (int i = 0; i < count; i++)
    {
        host[static_cast<uint>(i)].iov_base = iov[i].base;
        host[static_cast<uint>(i)].iov_len = static_cast<size_t>(iov[i].length);
    }
    return true;
}

// The host msghdr of a cPosixMsg whose vectors live in 'host'.
void toHostMsg(const cPosixMsg& message, struct iovec* vectors, struct msghdr& out)
{
    memset(&out, 0, sizeof(out));
    out.msg_name = message.name;
    out.msg_namelen = message.nameLength;
    out.msg_iov = vectors;
    out.msg_iovlen = static_cast<size_t>(message.iovCount);
    out.msg_control = message.control;
    out.msg_controllen = static_cast<size_t>(message.controlLength);
    out.msg_flags = message.flags;
}

} // anonymous namespace

int64 cPosixSocket::socket(int domain, int type, int protocol)
{
    return socketResult(::socket(domain, type, protocol));
}

int64 cPosixSocket::socketPair(int domain, int type, int protocol, int fds[2])
{
#ifdef __linux__
    return socketResult(::socketpair(domain, type, protocol, fds));
#else
    (void)domain; (void)type; (void)protocol; (void)fds;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixSocket::bind(int fd, const void* address, uint32 length)
{
    return socketResult(::bind(fd, static_cast<const struct sockaddr*>(address), static_cast<socklen_t>(length)));
}

int64 cPosixSocket::listen(int fd, int backlog)
{
    return socketResult(::listen(fd, backlog));
}

int64 cPosixSocket::accept(int fd, void* address, uint32* length, int flags)
{
#ifdef __linux__
    socklen_t hostLength = length ? static_cast<socklen_t>(*length) : 0;
    const int64 result = socketResult(::accept4(fd, static_cast<struct sockaddr*>(address),
                                                length ? &hostLength : nullptr, flags));
    if (result >= 0 && length)
        *length = static_cast<uint32>(hostLength);
    return result;
#else
    (void)fd; (void)address; (void)length; (void)flags;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixSocket::connect(int fd, const void* address, uint32 length)
{
    return socketResult(::connect(fd, static_cast<const struct sockaddr*>(address), static_cast<socklen_t>(length)));
}

int64 cPosixSocket::getSockName(int fd, void* address, uint32* length)
{
    socklen_t hostLength = static_cast<socklen_t>(*length);
    const int64 result = socketResult(::getsockname(fd, static_cast<struct sockaddr*>(address), &hostLength));
    if (result >= 0)
        *length = static_cast<uint32>(hostLength);
    return result;
}

int64 cPosixSocket::getPeerName(int fd, void* address, uint32* length)
{
    socklen_t hostLength = static_cast<socklen_t>(*length);
    const int64 result = socketResult(::getpeername(fd, static_cast<struct sockaddr*>(address), &hostLength));
    if (result >= 0)
        *length = static_cast<uint32>(hostLength);
    return result;
}

int64 cPosixSocket::sendTo(int fd, const void* buffer, uint64 length, int flags, const void* address,
                           uint32 addressLength)
{
    return socketResult(::sendto(fd, buffer, static_cast<size_t>(length), flags,
                                 static_cast<const struct sockaddr*>(address),
                                 static_cast<socklen_t>(addressLength)));
}

int64 cPosixSocket::recvFrom(int fd, void* buffer, uint64 length, int flags, void* address, uint32* addressLength)
{
    socklen_t hostLength = addressLength ? static_cast<socklen_t>(*addressLength) : 0;
    const int64 result = socketResult(::recvfrom(fd, buffer, static_cast<size_t>(length), flags,
                                                 static_cast<struct sockaddr*>(address),
                                                 addressLength ? &hostLength : nullptr));
    if (result >= 0 && addressLength)
        *addressLength = static_cast<uint32>(hostLength);
    return result;
}

int64 cPosixSocket::sendMsg(int fd, const cPosixMsg* message, int flags)
{
    cArray<struct iovec> vectors;
    if (!hostIovecs(message->iov, message->iovCount, vectors))
        return -(int64)EINVAL;
    struct msghdr host;
    toHostMsg(*message, vectors.isEmpty() ? nullptr : vectors.getBuffer(), host);
    return socketResult(::sendmsg(fd, &host, flags));
}

int64 cPosixSocket::recvMsg(int fd, cPosixMsg* message, int flags)
{
    cArray<struct iovec> vectors;
    if (!hostIovecs(message->iov, message->iovCount, vectors))
        return -(int64)EINVAL;
    struct msghdr host;
    toHostMsg(*message, vectors.isEmpty() ? nullptr : vectors.getBuffer(), host);
    const int64 result = socketResult(::recvmsg(fd, &host, flags));
    if (result >= 0)
    {
        message->nameLength = static_cast<uint32>(host.msg_namelen);
        message->controlLength = static_cast<uint64>(host.msg_controllen);
        message->flags = host.msg_flags;
    }
    return result;
}

int64 cPosixSocket::setSockOpt(int fd, int level, int name, const void* value, uint32 length)
{
    return socketResult(::setsockopt(fd, level, name, value, static_cast<socklen_t>(length)));
}

int64 cPosixSocket::getSockOpt(int fd, int level, int name, void* value, uint32* length)
{
    socklen_t hostLength = static_cast<socklen_t>(*length);
    const int64 result = socketResult(::getsockopt(fd, level, name, value, &hostLength));
    if (result >= 0)
        *length = static_cast<uint32>(hostLength);
    return result;
}

int64 cPosixSocket::shutdown(int fd, int how)
{
    return socketResult(::shutdown(fd, how));
}
