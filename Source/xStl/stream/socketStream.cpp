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


#ifdef __APPLE__
#include <sys/types.h>
#endif

#include "xStl/xStlPrecompiled.h"

/*
* socketstream.cpp
*
* Implementation file.
*
* Author: Elad Raz <e@eladraz.com>
*/

#include "xStl/types.h"
#include "xStl/stream/basicIO.h"
#include "xStl/stream/socketStream.h"
#include "xStl/stream/traceStream.h"
#include "xStl/data/utf16.h"
#include "xStl/data/nstring.h"

#if defined(XSTL_WINDOWS)
#pragma comment(lib, "ws2_32.lib")
#endif

#ifdef XSTL_LINUX
#include <sys/select.h>
#include <sys/uio.h>
#include <netinet/tcp.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#define SO_DONTLINGER   (unsigned int)(~SO_LINGER)
#endif

// FD_SET writes past the fd_set when the descriptor is >= FD_SETSIZE.
static void setSocketFd(SOCKET handle, fd_set* set)
{
#ifdef XSTL_LINUX
    if ((handle < 0) || (handle >= FD_SETSIZE))
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }
#endif
    FD_SET(handle, set);
}

/*
* The default timeout values.
*/
const TIMEVAL INFINITE_TIMEOUT = {-1, -1};   // 0xFFFFFFFF seconds
const TIMEVAL DEFAULT_READ_TIMEOUT = {1,0};   // 1 second timeout
const TIMEVAL DEFAULT_WRITE_TIMEOUT = {1,0};  // 1 second timeout

namespace {

#if defined(XSTL_WINDOWS)
const int ERR_INTERRUPTED = WSAEINTR;

int lastSocketError()
{
    return WSAGetLastError();
}

bool isWouldBlock(int error)
{
    return error == WSAEWOULDBLOCK;
}
#else
const int ERR_INTERRUPTED = EINTR;

int lastSocketError()
{
    return errno;
}

bool isWouldBlock(int error)
{
    return (error == EAGAIN) || (error == EWOULDBLOCK);
}
#endif

// Flags for send(): SIGPIPE is never raised. macOS has no flag for it; the
// socket option SO_NOSIGPIPE is set on every socket instead.
#if defined(MSG_NOSIGNAL)
const int SEND_FLAGS = MSG_NOSIGNAL;
#else
const int SEND_FLAGS = 0;
#endif

// The length argument of recv() and send() is an int
int chunkSize(uint64 length)
{
    return (length > (uint64)MAX_INT32) ? MAX_INT32 : (int)length;
}

#if !defined(XSTL_WINDOWS) && !defined(__linux__)
// Clear SIGPIPE for a socket where the platform has SO_NOSIGPIPE (macOS)
void disableSigPipe(SOCKET s)
{
#if defined(SO_NOSIGPIPE)
    int flags = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, (const char*)&flags, sizeof(flags));
#else
    UNUSED_PARAM(s);
#endif
}
#endif

// Accept one connection. The new socket is close-on-exec (not inheritable on
// Windows). EINTR is retried. Returns INVALID_SOCKET, with 'error' set, on
// failure. addr may be NULL (the peer address is not wanted).
SOCKET acceptConnection(SOCKET listener, LPSOCKADDR addr, int size, int& error)
{
    for (;;)
    {
#if defined(XSTL_WINDOWS)
        int length = size;
        SOCKET s = ::accept(listener, addr, addr ? &length : NULL);
        if (s != INVALID_SOCKET)
        {
            SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
        }
#else
        socklen_t length = (socklen_t)size;
#if defined(__linux__)
        SOCKET s = ::accept4(listener, addr, addr ? &length : NULL, SOCK_CLOEXEC);
#else
        SOCKET s = ::accept(listener, addr, addr ? &length : NULL);
        if (s != INVALID_SOCKET)
        {
            fcntl(s, F_SETFD, FD_CLOEXEC);
            disableSigPipe(s);
        }
#endif
#endif
        if (s != INVALID_SOCKET)
        {
            return s;
        }
        error = lastSocketError();
        if (error != ERR_INTERRUPTED)
        {
            return INVALID_SOCKET;
        }
    }
}

} // namespace

/***
* socketInitSingleton implementation.
*/

socketInitSingleton::~socketInitSingleton()
{
#ifdef XSTL_WINDOWS
    /* Windows cleanup */
    WSACleanup();
#endif
}

socketInitSingleton& socketInitSingleton::GetHandle()
{
    static socketInitSingleton m_handle;
    return m_handle;
}

void socketInitSingleton::init()
{
}

socketInitSingleton::socketInitSingleton()
{
#ifdef XSTL_WINDOWS
    // Winsock 2: WSAPoll, AF_UNIX (afunix.h) and WSASocketW
    WSAStartup(MAKEWORD(2, 2), &data);
#endif
}

/***
* cSocketStream implementation.
*/

cSocketStream::cSocketStream(const TIMEVAL readTimeout /* = DEFAULT_READ_TIMEOUT */,
    const TIMEVAL writeTimeout /* = DEFAULT_WRITE_TIMEOUT */)
{
    socketInitSingleton::GetHandle().init();
    m_handle = INVALID_SOCKET;
    m_isInit = false;
    m_isClosed = false;
    m_writeTimeout = writeTimeout;
    m_readTimeout  = readTimeout;
    initSeek();
}

cSocketStream::~cSocketStream()
{
    close();
}

void cSocketStream::initSeek()
{
    canLength        = false;
    canSeekFromBegin = false;
    canSeekForward   = true;
    canSeekBackward  = false;
    canSeekFromEnd   = false;
    canGetPointer    = false;
}

SOCKET cSocketStream::getHandler() const
{
    return m_handle;
};

void cSocketStream::openSocket(int protocol, int type, int af, bool disableNagle)
{
    if (m_isInit)
    {
        close();
    }

#if defined(XSTL_WINDOWS)
    m_handle = WSASocketW(af, type, protocol, NULL, 0,
                          WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
#elif defined(__linux__)
    m_handle = ::socket(af, type | SOCK_CLOEXEC, protocol);
#else
    m_handle = ::socket(af, type, protocol);
#endif
    if (m_handle == INVALID_SOCKET)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_CREATION_FAILED);
    }
    m_isInit = true;
    m_isClosed = false;

#if !defined(XSTL_WINDOWS) && !defined(__linux__)
    fcntl(m_handle, F_SETFD, FD_CLOEXEC);
    disableSigPipe(m_handle);
#endif

    if (disableNagle && (af == AF_INET))
    {
        int flags = 1;
        if (setsockopt(m_handle, IPPROTO_TCP, TCP_NODELAY,
                       (const char*)&flags, sizeof(flags)) != 0)
        {
            traceHigh("cSocketStream::create(): TCP_NODELAY failed" << endl);
            // No need to throw an exception
        }
        if (setsockopt(m_handle, SOL_SOCKET, SO_DONTLINGER,
                       (const char*)&flags, sizeof(flags)) != 0)
        {
            traceHigh("cSocketStream::create(): SO_DONTLINGER failed" << endl);
        }
        flags = FALSE;
        if (setsockopt(m_handle, SOL_SOCKET, SO_DEBUG,
                       (const char*)&flags, sizeof(flags)) != 0)
        {
            traceHigh("cSocketStream::create(): SO_DEBUG failed" << endl);
        }
    }

#ifdef XSTL_LINUX
    if (af != AF_UNIX)
    {
        int flags = 1;
        if (setsockopt(m_handle, SOL_SOCKET, SO_REUSEADDR,
                       (const char*)&flags, sizeof(flags)) != 0)
        {
            traceHigh("cSocketStream::create(): SO_REUSEADDR failed" << endl);
        }
    }
#endif
}

void cSocketStream::create(int protocol, /* = IPPROTO_TCP, */
    int type,     /* = SOCK_STREAM, */
    int af        /* = AF_INET      */,
    bool disableNagle)
{
    openSocket(protocol, type, af, disableNagle);
}

void cSocketStream::create(const cSockAddr& addressOfFamily, int type)
{
    openSocket(0, type, addressOfFamily.getAddr()->sa_family, false);
}

void cSocketStream::close()
{
    if (m_isInit)
    {
#if defined(XSTL_WINDOWS) || defined (XSTL_CE)
        // Windows has a special function for closing a socket
        closesocket(m_handle);
#else
#ifdef XSTL_LINUX
        ::shutdown(m_handle, SHUT_RDWR);
        ::close(m_handle);
#else
#error  "Over here!"
#endif
#endif
        m_isInit = false;
        m_handle = INVALID_SOCKET;
    }
}

void cSocketStream::setNonBlocking(bool enable)
{
    if (!m_isInit)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }
#if defined(XSTL_WINDOWS)
    u_long mode = enable ? 1 : 0;
    if (ioctlsocket(m_handle, FIONBIO, &mode) != 0)
#else
    int flags = fcntl(m_handle, F_GETFL, 0);
    if ((flags < 0) || (fcntl(m_handle, F_SETFL,
            enable ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK)) < 0))
#endif
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_OPTION_FAILED);
    }
}

void cSocketStream::setCloseOnExec(bool enable)
{
    if (!m_isInit)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }
#if defined(XSTL_WINDOWS)
    if (!SetHandleInformation((HANDLE)m_handle, HANDLE_FLAG_INHERIT,
                              enable ? 0 : HANDLE_FLAG_INHERIT))
#else
    int flags = fcntl(m_handle, F_GETFD, 0);
    if ((flags < 0) || (fcntl(m_handle, F_SETFD,
            enable ? (flags | FD_CLOEXEC) : (flags & ~FD_CLOEXEC)) < 0))
#endif
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_OPTION_FAILED);
    }
}

#ifndef XSTL_CE
void cSocketStream::resolveTcp(const cString& host, uint16 port, cArray<TcpAddress>& addresses)
{
    socketInitSingleton::GetHandle().init();
    addrinfo hints = {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_NUMERICSERV;
    addrinfo* first = NULL;
    const cNString hostUtf8 = cUtf16::toUtf8(host);
    if (getaddrinfo(hostUtf8.getBuffer(),
                    cString(uint32(port)).getASCIIstring().getBuffer(), &hints, &first) != 0)
        return;
    // Preserve the resolver's order. Copy each address into the result
    // because freeaddrinfo() releases the storage behind ai_addr.
    XSTL_TRY
    {
        for (addrinfo* item = first; item != NULL; item = item->ai_next)
        {
            TcpAddress endpoint = {};
            if ((item->ai_family != AF_INET && item->ai_family != AF_INET6) ||
                item->ai_addrlen > sizeof(endpoint.address)) continue;
            endpoint.length = static_cast<uint>(item->ai_addrlen);
            cOS::memcpy(&endpoint.address, item->ai_addr, endpoint.length);
            addresses.append(endpoint);
        }
    }
    XSTL_CATCH_ALL
    {
        freeaddrinfo(first);
        XSTL_RETHROW;
    }
    freeaddrinfo(first);
}
#endif

bool cSocketStream::startConnect(const SOCKADDR* name, unsigned int size)
{
    if (!m_isInit) XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    if (::connect(m_handle, name, size) == 0) return true;
#if defined(XSTL_WINDOWS)
    if (lastSocketError() == WSAEWOULDBLOCK) return false;
#else
    if (lastSocketError() == EINPROGRESS) return false;
#endif
    XSTL_THROW(cSocketException, SOCKETEXCEPTION_CONNECT);
}

bool cSocketStream::finishConnect() const
{
    // Write readiness signals completion even when the connection failed.
    // Read SO_ERROR once to obtain the result of the pending connect.
    int error = 0;
#if defined(XSTL_WINDOWS)
    int size = sizeof(error);
#else
    socklen_t size = sizeof(error);
#endif
    return m_isInit && getsockopt(m_handle, SOL_SOCKET, SO_ERROR,
                                  (char*)&error, &size) == 0 && error == 0;
}

void cSocketStream::connect(LPSOCKADDR name, unsigned int size)
{
    // Perform the socket call
    int ret = ::connect(m_handle, name, size);
    if (ret != 0)
    {
        // Error at connection
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_CONNECT);
    }
}

void cSocketStream::connect(const cSockAddr& addr)
{
    connect(addr.getAddr(), addr.getSize());
}

void cSocketStream::bind(LPSOCKADDR name, unsigned int size)
{
    // Perform the socket call
    int ret = ::bind(m_handle, name, size);
    if (ret != 0)
    {
        // Error at connection
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_BIND);
    }
}

void cSocketStream::bind(const cSockAddr& addr)
{
    bind(addr.getAddr(), addr.getSize());
}

void cSocketStream::listen(unsigned int backlog /* = SOMAXCONN */)
{
    int ret = ::listen(m_handle, backlog);
    if (ret != 0)
    {
        // Error at connection
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_LISTEN);
    }
}

void cSocketStream::accept(cSocketStream & newSocket, LPSOCKADDR addr, int size)
{
    // Close the previous connection, if it exists
    newSocket.close();

    int error = 0;
    SOCKET mRet = acceptConnection(m_handle, addr, size, error);
    if (mRet == INVALID_SOCKET)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_ACCEPT);
    }
    newSocket.m_isInit = true;
    newSocket.m_isClosed = false;
    newSocket.m_handle = mRet;
}

void cSocketStream::accept(cSocketStream & newSocket, cSockAddr& addr)
{
    accept(newSocket, addr.getAddr(), addr.getSize());
}

bool cSocketStream::tryAccept(cSocketStream& newSocket)
{
    if (!m_isInit)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }
    newSocket.close();

    int error = 0;
    SOCKET mRet = acceptConnection(m_handle, NULL, 0, error);
    if (mRet == INVALID_SOCKET)
    {
        if (isWouldBlock(error))
        {
            return false;
        }
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_ACCEPT);
    }
    newSocket.m_isInit = true;
    newSocket.m_isClosed = false;
    newSocket.m_handle = mRet;
    return true;
}

uint cSocketStream::length() const
{
    ASSERT(false);
    if (m_isInit)
    {
        fd_set  readfds;
        TIMEVAL timeout = {0,0}; /* Don't wait */
        FD_ZERO(&readfds);
        setSocketFd(m_handle, &readfds);
        select((int)(m_handle) + 1, &readfds, NULL, NULL, &timeout);
        if (FD_ISSET(m_handle, &readfds))
        {
            return 1;
        } else
        {
            // Timeout
            return 0;
        }
    } else
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
        return 0;
    }
}

uint cSocketStream::getPointer() const
{
    ASSERT(false);
    return 0;
}

uint cSocketStream::write(const void *buffer, const uint length)
{
    unsigned int written = 0;

    // Check whether the socket is OK
    if (m_isInit)
    {
        // Write FD
        fd_set writefd;
        FD_ZERO(&writefd);
        setSocketFd(m_handle, &writefd);

        // Error FD
        fd_set errorfd;
        FD_ZERO(&errorfd);
        setSocketFd(m_handle, &errorfd);

        TIMEVAL writeTimeout = m_writeTimeout;
        select((int)(m_handle) + 1, NULL, &writefd, &errorfd, &writeTimeout);
        if (m_isClosed || FD_ISSET(m_handle, &errorfd))
        {
            // An error occurred or the socket closed
            XSTL_THROW(cSocketException, SOCKETEXCEPTION_WRITE_FAILED);
        }

        // Check for write permissions
        if (!FD_ISSET(m_handle, &writefd))
        {
            // Timeout reached.
            return 0;
        }

        if((written = ::send(m_handle, (const char *)buffer, length, SEND_FLAGS)) == (unsigned int)SOCKET_ERROR)
        {
            XSTL_THROW(cSocketException, SOCKETEXCEPTION_WRITE_FAILED);
        }
        return written;
    } else
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
        return 0;
    }
}

uint cSocketStream::read(void *buffer, const uint length)
{
    unsigned int bytesRead = 0;

    if (!m_isInit)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }

    fd_set readfd ;
    FD_ZERO(&readfd);
    setSocketFd(m_handle, &readfd);

    // Error FD
    fd_set errorfd;
    FD_ZERO(&errorfd);
    setSocketFd(m_handle, &errorfd);

    TIMEVAL readTimeout = m_readTimeout;
    select((int)(m_handle) + 1, &readfd, NULL, &errorfd, &readTimeout);
    if (m_isClosed || FD_ISSET(m_handle, &errorfd))
    {
        // An error occurred or the socket closed
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_READ_FAILED);
    }

    if (!FD_ISSET(m_handle, &readfd))
    {
        return 0;
    }

    if ((bytesRead = recv(m_handle, (char *)buffer, length, 0)) ==
            (unsigned int)SOCKET_ERROR)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_READ_FAILED);
    }
    if (bytesRead == 0)
    {
        // Zero bytes on a readable socket: the peer closed the connection
        m_isClosed = true;
    }
    return bytesRead;
}

int64 cSocketStream::receive(void* buffer, uint64 length)
{
    if (!m_isInit)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }
    if (length == 0)
    {
        return 0;
    }
    for (;;)
    {
        int count = (int)::recv(m_handle, (char*)buffer, chunkSize(length), 0);
        if (count > 0)
        {
            return count;
        }
        if (count == 0)
        {
            // Orderly shutdown by the peer
            m_isClosed = true;
            return 0;
        }
        int error = lastSocketError();
        if (error == ERR_INTERRUPTED)
        {
            continue;
        }
        if (isWouldBlock(error))
        {
            return IO_WOULD_BLOCK;
        }
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_READ_FAILED);
    }
}

int64 cSocketStream::send(const void* buffer, uint64 length)
{
    if (!m_isInit)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }
    if (length == 0)
    {
        return 0;
    }
    for (;;)
    {
        int count = (int)::send(m_handle, (const char*)buffer,
                                chunkSize(length), SEND_FLAGS);
        if (count >= 0)
        {
            return count;
        }
        int error = lastSocketError();
        if (error == ERR_INTERRUPTED)
        {
            continue;
        }
        if (isWouldBlock(error))
        {
            return IO_WOULD_BLOCK;
        }
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_WRITE_FAILED);
    }
}

int64 cSocketStream::sendVector(const cPosixIoVec* iov, int count)
{
    if (!m_isInit)
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_NOT_INIT);
    }
    if ((count < 0) || (count > cPosixFile::MAX_IOVECS))
    {
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_WRITE_FAILED);
    }
    if (count == 0)
    {
        return 0;
    }

#if defined(XSTL_WINDOWS)
    WSABUF host[cPosixFile::MAX_IOVECS];
    for (int i = 0; i < count; i++)
    {
        host[i].buf = (CHAR*)iov[i].base;
        host[i].len = (ULONG)iov[i].length;
    }
    DWORD sent = 0;
    if (WSASend(m_handle, host, (DWORD)count, &sent, 0, NULL, NULL) == 0)
    {
        return (int64)sent;
    }
    if (isWouldBlock(lastSocketError()))
    {
        return IO_WOULD_BLOCK;
    }
    XSTL_THROW(cSocketException, SOCKETEXCEPTION_WRITE_FAILED);
#else
    struct iovec host[cPosixFile::MAX_IOVECS];
    for (int i = 0; i < count; i++)
    {
        host[i].iov_base = iov[i].base;
        host[i].iov_len = (size_t)iov[i].length;
    }
    struct msghdr message;
    memset(&message, 0, sizeof(message));
    message.msg_iov = host;
    message.msg_iovlen = (size_t)count;

    for (;;)
    {
        ssize_t written = ::sendmsg(m_handle, &message, SEND_FLAGS);
        if (written >= 0)
        {
            return (int64)written;
        }
        int error = lastSocketError();
        if (error == ERR_INTERRUPTED)
        {
            continue;
        }
        if (isWouldBlock(error))
        {
            return IO_WOULD_BLOCK;
        }
        XSTL_THROW(cSocketException, SOCKETEXCEPTION_WRITE_FAILED);
    }
#endif
}

void cSocketStream::seek(const int distance, const basicInput::seekMethod method)
{
    if (!__canSeek(distance, method))
    {
        XSTL_THROW(cException, EXCEPTION_SEEK_ERROR);
    }

    // Distance is positive and method is IO_SEEK_CUR
    cBuffer temp;
    pipeRead(temp, distance);
}

void cSocketStream::flush()
{
}

bool cSocketStream::isEOS()
{
    fd_set errorfd;
    FD_ZERO(&errorfd);
    setSocketFd(m_handle, &errorfd);
    TIMEVAL zero_time = {0,1};
    select((int)(m_handle) + 1, NULL, NULL, &errorfd, &zero_time);
    if (FD_ISSET(m_handle, &errorfd))
    {
        // An error had occurred
        return true;
    }
    if (m_isClosed)
    {
        return true;
    }

    // Readable with nothing to read: the peer closed the connection
    fd_set readfd;
    FD_ZERO(&readfd);
    setSocketFd(m_handle, &readfd);
    TIMEVAL now = {0,0};
    if (select((int)(m_handle) + 1, &readfd, NULL, NULL, &now) > 0)
    {
        char probe;
        if (::recv(m_handle, &probe, 1, MSG_PEEK) == 0)
        {
            m_isClosed = true;
            return true;
        }
    }

    // There aren't any errors.
    return false;
}
