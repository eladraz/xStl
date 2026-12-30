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
#include <pthread.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <string.h>
#ifdef __APPLE__
#include <fcntl.h>
#include <unistd.h>
#endif
#include "xStl/data/array.h"
#include "xStl/os/mutex.h"
#include "xStl/os/posixSocket.h"

namespace {

// -errno on failure, the result otherwise (the host errno is read at once).
int64 socketResult(long long result)
{
    return (result < 0) ? -(int64)errno : (int64)result;
}

// A host that honours MSG_NOSIGNAL per call. Darwin SDKs define the flag, but older Darwin kernels do not accept it,
// so Darwin always takes the disposition scope below.
#if defined(MSG_NOSIGNAL) && !defined(__APPLE__)
#define POSIX_SOCKET_SEND_NOSIGNAL (1)
#endif

// The host flags of a send: where the host has MSG_NOSIGNAL it is passed per call.
int sendFlags(int flags, bool noSigPipe)
{
#if defined(POSIX_SOCKET_SEND_NOSIGNAL)
    return noSigPipe ? (flags | MSG_NOSIGNAL) : flags;
#else
    (void)noSigPipe;
    return flags;
#endif
}

#if !defined(POSIX_SOCKET_SEND_NOSIGNAL)
// The sends of a scope share one lock, so the disposition saved by one send is the one it restores.
cMutex& noSigPipeLock()
{
    static cMutex lock;
    return lock;
}

// A host without MSG_NOSIGNAL (Darwin) has no per-call flag, and SO_NOSIGPIPE is refused on some sockets (AF_UNIX
// socketpairs fail with EINVAL). Blocking SIGPIPE in the sending thread is not enough: the kernel may deliver the
// signal to another thread that does not block it, and that ends the process. A signal generated while SIGPIPE is
// ignored is discarded, so the disposition is set to ignore for the duration of the send, under the lock. A SIGPIPE
// that is already pending is left alone: setting ignore would discard it, so the disposition is not changed then.
class cNoSigPipeScope
{
public:
    explicit cNoSigPipeScope(bool active) : m_locked(false), m_swapped(false)
    {
        if (!active)
            return;
        noSigPipeLock().lock();
        m_locked = true;
        if (isPending())
            return;
        struct sigaction ignore;
        memset(&ignore, 0, sizeof(ignore));
        ignore.sa_handler = SIG_IGN;
        sigemptyset(&ignore.sa_mask);
        m_swapped = (sigaction(SIGPIPE, &ignore, &m_saved) == 0);
    }

    ~cNoSigPipeScope() { release(); }

    // Ends the scope and returns 'result' (already -errno or the byte count). errno is kept.
    int64 finish(int64 result)
    {
        const int savedErrno = errno;
        release();
        errno = savedErrno;
        return result;
    }

private:
    cNoSigPipeScope(const cNoSigPipeScope&);
    cNoSigPipeScope& operator=(const cNoSigPipeScope&);

    void release()
    {
        if (m_swapped)
        {
            sigaction(SIGPIPE, &m_saved, NULL);
            m_swapped = false;
        }
        if (m_locked)
        {
            m_locked = false;
            noSigPipeLock().unlock();
        }
    }

    // SIGPIPE is pending for the thread or the process. It is blocked here only for the query.
    static bool isPending()
    {
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGPIPE);
        sigset_t old;
        if (pthread_sigmask(SIG_BLOCK, &set, &old) != 0)
            return true;
        sigset_t pending;
        sigemptyset(&pending);
        const bool result = (sigpending(&pending) == 0) && (sigismember(&pending, SIGPIPE) == 1);
        pthread_sigmask(SIG_SETMASK, &old, NULL);
        return result;
    }

    bool m_locked;
    bool m_swapped;
    struct sigaction m_saved;
};
#else
// The host flag does the job: the scope does nothing.
class cNoSigPipeScope
{
public:
    explicit cNoSigPipeScope(bool active) { (void)active; }
    int64 finish(int64 result) { return result; }
};
#endif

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

#ifdef __APPLE__
// Darwin has no SOCK_NONBLOCK or SOCK_CLOEXEC in socket(2) or accept(2). The
// interface passes the Linux values, which are applied with fcntl(2) after the
// call (so, unlike the Linux calls, the change is not atomic)
#define DARWIN_SOCK_NONBLOCK (0x800)  // SOCK_NONBLOCK (Linux value)
#define DARWIN_SOCK_CLOEXEC (0x80000) // SOCK_CLOEXEC (Linux value)
#define DARWIN_SOCK_FLAGS (DARWIN_SOCK_NONBLOCK | DARWIN_SOCK_CLOEXEC)

// Applies the flags to a descriptor: FD_CLOEXEC and O_NONBLOCK. -errno on failure.
int64 darwinSetSockFlags(int fd, int flags)
{
    if ((flags & DARWIN_SOCK_CLOEXEC) != 0 && fcntl(fd, F_SETFD, FD_CLOEXEC) == -1)
        return -(int64)errno;
    if ((flags & DARWIN_SOCK_NONBLOCK) != 0)
    {
        int status = fcntl(fd, F_GETFL, 0);
        if (status == -1 || fcntl(fd, F_SETFL, status | O_NONBLOCK) == -1)
            return -(int64)errno;
    }
    return 0;
}

// socketpair with the flags carried in 'type'. Both ends are closed on failure.
int64 darwinSocketPair(int domain, int type, int protocol, int fds[2])
{
    const int flags = type & DARWIN_SOCK_FLAGS;
    if (::socketpair(domain, type & ~DARWIN_SOCK_FLAGS, protocol, fds) != 0)
        return -(int64)errno;
    for (int i = 0; i < 2; i++)
    {
        const int64 status = darwinSetSockFlags(fds[i], flags);
        if (status != 0)
        {
            close(fds[0]);
            close(fds[1]);
            return status;
        }
    }
    return 0;
}

// accept with the flags applied to the new socket. Unknown flag bits are
// -EINVAL before the descriptor is looked at, as accept4 does on Linux.
int64 darwinAccept(int fd, void* address, uint32* length, int flags)
{
    if ((flags & ~DARWIN_SOCK_FLAGS) != 0)
        return -(int64)EINVAL;
    socklen_t hostLength = length ? static_cast<socklen_t>(*length) : 0;
    const int accepted = ::accept(fd, static_cast<struct sockaddr*>(address),
                                  length ? &hostLength : nullptr);
    if (accepted < 0)
        return -(int64)errno;
    const int64 status = darwinSetSockFlags(accepted, flags);
    if (status != 0)
    {
        close(accepted);
        return status;
    }
    if (length)
        *length = static_cast<uint32>(hostLength);
    return accepted;
}
#endif

} // anonymous namespace

int64 cPosixSocket::socket(int domain, int type, int protocol)
{
    return socketResult(::socket(domain, type, protocol));
}

int64 cPosixSocket::socketPair(int domain, int type, int protocol, int fds[2])
{
#ifdef __linux__
    return socketResult(::socketpair(domain, type, protocol, fds));
#elif defined(__APPLE__)
    return darwinSocketPair(domain, type, protocol, fds);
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
#elif defined(__APPLE__)
    return darwinAccept(fd, address, length, flags);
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
                           uint32 addressLength, bool noSigPipe)
{
    cNoSigPipeScope scope(noSigPipe);
    return scope.finish(socketResult(::sendto(fd, buffer, static_cast<size_t>(length),
                                              sendFlags(flags, noSigPipe),
                                              static_cast<const struct sockaddr*>(address),
                                              static_cast<socklen_t>(addressLength))));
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

int64 cPosixSocket::sendMsg(int fd, const cPosixMsg* message, int flags, bool noSigPipe)
{
    cArray<struct iovec> vectors;
    if (!hostIovecs(message->iov, message->iovCount, vectors))
        return -(int64)EINVAL;
    struct msghdr host;
    toHostMsg(*message, vectors.isEmpty() ? nullptr : vectors.getBuffer(), host);
    cNoSigPipeScope scope(noSigPipe);
    return scope.finish(socketResult(::sendmsg(fd, &host, sendFlags(flags, noSigPipe))));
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
