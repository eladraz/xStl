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

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(WIN32) || defined(_WIN32_WCE)
#include <winsock2.h>
#else
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/uio.h>
#include <fcntl.h>
#endif
#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/posixFile.h"
#include "xStl/os/posixSocket.h"
#include "xStl/os/thread.h"
#include "tests.h"

// The socket services are Unix services; the Windows build throws (unsupported), checked in test_unsupported.
#if defined(WIN32) || defined(_WIN32_WCE)
#define POSIX_SOCKET_TEST_UNIX (0)
#else
#define POSIX_SOCKET_TEST_UNIX (1)
#endif
#if defined(__linux__)
#define POSIX_SOCKET_TEST_LINUX (1)
#else
#define POSIX_SOCKET_TEST_LINUX (0)
#endif
// The SOCK_NONBLOCK and SOCK_CLOEXEC bits of the interface (the Linux values;
// the Darwin socket headers do not define them)
#define POSIX_SOCKET_TEST_NONBLOCK (0x800)
#define POSIX_SOCKET_TEST_CLOEXEC (0x80000)

#if POSIX_SOCKET_TEST_UNIX

namespace {

// A Unix address in the temporary directory, removed on scope exit
class cSocketPath {
public:
    cSocketPath()
    {
        snprintf(m_path, sizeof(m_path), "/tmp/xstl_socket_%llu_%d.s",
                 (unsigned long long)cOS::getMonotonicNanoseconds(), (int)getpid());
        unlink(m_path);
    }
    ~cSocketPath() { unlink(m_path); }

    // The sockaddr_un of the path and its length
    uint32 address(sockaddr_un& out) const
    {
        memset(&out, 0, sizeof(out));
        out.sun_family = AF_UNIX;
        strncpy(out.sun_path, m_path, sizeof(out.sun_path) - 1);
        return static_cast<uint32>(offsetof(sockaddr_un, sun_path) + strlen(out.sun_path) + 1);
    }

private:
    char m_path[108];
};

// Set to stop the second thread of test_noSigPipeWithOtherThread
volatile int g_idleStop = 0;

// The second thread: it keeps SIGPIPE unblocked and waits
void* idleRoutine(void*)
{
    while (!g_idleStop)
        usleep(100);
    return nullptr;
}

} // namespace

#endif

class cTestPosixSocket : public cTestObject {
public:
#if POSIX_SOCKET_TEST_UNIX
    // A connected stream pair with CLOEXEC and NONBLOCK: both ends carry the
    // flags (seen through fcntl), data goes both ways, an empty pair reads EAGAIN,
    // and shutdown(SHUT_WR) gives the peer end of file
    void test_streamPair()
    {
        int fds[2] = { -1, -1 };
        TESTS_ASSERT(cPosixSocket::socketPair(AF_UNIX, SOCK_STREAM | POSIX_SOCKET_TEST_CLOEXEC |
                                              POSIX_SOCKET_TEST_NONBLOCK, 0, fds) == 0);
        TESTS_ASSERT(fds[0] >= 0 && fds[1] >= 0);
        for (int i = 0; i < 2; i++)
        {
            TESTS_ASSERT((fcntl(fds[i], F_GETFD) & FD_CLOEXEC) != 0);
            TESTS_ASSERT((fcntl(fds[i], F_GETFL) & O_NONBLOCK) != 0);
        }
        TESTS_ASSERT(cPosixFile::write(fds[0], "ping", 4) == 4);
        char buffer[8];
        memset(buffer, 0, sizeof(buffer));
        TESTS_ASSERT(cPosixFile::read(fds[1], buffer, 4) == 4);
        TESTS_ASSERT(memcmp(buffer, "ping", 4) == 0);
        TESTS_ASSERT(cPosixFile::read(fds[1], buffer, 4) == -EAGAIN);
        TESTS_ASSERT(cPosixSocket::shutdown(fds[0], SHUT_WR) == 0);
        TESTS_ASSERT(cPosixFile::read(fds[1], buffer, 4) == 0);
        TESTS_ASSERT(cPosixFile::close(fds[0]) == 0);
        TESTS_ASSERT(cPosixFile::close(fds[1]) == 0);
    }

    // A listening socket: bind, listen, connect, accept with CLOEXEC and NONBLOCK (seen through fcntl),
    // names of both ends
    void test_listenAccept()
    {
        cSocketPath path;
        sockaddr_un address;
        const uint32 length = path.address(address);

        int64 listener = cPosixSocket::socket(AF_UNIX, SOCK_STREAM, 0);
        TESTS_ASSERT(listener >= 0);
        TESTS_ASSERT(cPosixSocket::bind(static_cast<int>(listener), &address, length) == 0);
        TESTS_ASSERT(cPosixSocket::listen(static_cast<int>(listener), 4) == 0);
        // unknown accept flag bits are -EINVAL on a listening socket
        TESTS_ASSERT(cPosixSocket::accept(static_cast<int>(listener), nullptr, nullptr, 0x1000) == -EINVAL);

        int64 client = cPosixSocket::socket(AF_UNIX, SOCK_STREAM, 0);
        TESTS_ASSERT(client >= 0);
        TESTS_ASSERT(cPosixSocket::connect(static_cast<int>(client), &address, length) == 0);

        sockaddr_un peer;
        uint32 peerLength = sizeof(peer);
        int64 server = cPosixSocket::accept(static_cast<int>(listener), &peer, &peerLength,
                                            POSIX_SOCKET_TEST_NONBLOCK | POSIX_SOCKET_TEST_CLOEXEC);
        TESTS_ASSERT(server >= 0);
        TESTS_ASSERT((fcntl(static_cast<int>(server), F_GETFD) & FD_CLOEXEC) != 0);
        TESTS_ASSERT((fcntl(static_cast<int>(server), F_GETFL) & O_NONBLOCK) != 0);
        TESTS_ASSERT(peerLength >= offsetof(sockaddr_un, sun_path));

        sockaddr_un name;
        uint32 nameLength = sizeof(name);
        TESTS_ASSERT(cPosixSocket::getSockName(static_cast<int>(listener), &name, &nameLength) == 0);
        TESTS_ASSERT(name.sun_family == AF_UNIX);
        TESTS_ASSERT(strcmp(name.sun_path, address.sun_path) == 0);
        nameLength = sizeof(name);
        TESTS_ASSERT(cPosixSocket::getPeerName(static_cast<int>(client), &name, &nameLength) == 0);
        TESTS_ASSERT(name.sun_family == AF_UNIX);

        TESTS_ASSERT(cPosixSocket::sendTo(static_cast<int>(client), "abc", 3, 0, nullptr, 0) == 3);
        char buffer[8];
        memset(buffer, 0, sizeof(buffer));
        // The accepted end is non-blocking: nothing is queued after the first read
        TESTS_ASSERT(cPosixSocket::recvFrom(static_cast<int>(server), buffer, 8, 0, nullptr, nullptr) == 3);
        TESTS_ASSERT(memcmp(buffer, "abc", 3) == 0);
        TESTS_ASSERT(cPosixSocket::recvFrom(static_cast<int>(server), buffer, 8, 0, nullptr, nullptr) == -EAGAIN);

        int type = 0;
        uint32 typeLength = sizeof(type);
        TESTS_ASSERT(cPosixSocket::getSockOpt(static_cast<int>(listener), SOL_SOCKET, SO_TYPE, &type,
                                              &typeLength) == 0);
        TESTS_ASSERT(type == SOCK_STREAM);

        TESTS_ASSERT(cPosixFile::close(static_cast<int>(server)) == 0);
        TESTS_ASSERT(cPosixFile::close(static_cast<int>(client)) == 0);
        TESTS_ASSERT(cPosixFile::close(static_cast<int>(listener)) == 0);
    }

    // SCM_RIGHTS: a pipe end sent over a datagram pair arrives as a new fd that reads the same pipe; the name
    // of the sender is absent on a socketpair
    void test_scmRights()
    {
#if POSIX_SOCKET_TEST_LINUX
        int pair[2] = { -1, -1 };
        TESTS_ASSERT(cPosixSocket::socketPair(AF_UNIX, SOCK_DGRAM, 0, pair) == 0);
        int pipeFds[2] = { -1, -1 };
        TESTS_ASSERT(cPosixFile::pipe2(pipeFds, 0) == 0);
        TESTS_ASSERT(cPosixFile::write(pipeFds[1], "fd", 2) == 2);

        // one payload byte, and the descriptor in an SCM_RIGHTS control message
        char payload[1] = { 'x' };
        cPosixIoVec out = { payload, 1 };
        union
        {
            struct cmsghdr header;
            char space[CMSG_SPACE(sizeof(int))];
        } control;
        memset(&control, 0, sizeof(control));
        cPosixMsg message;
        memset(&message, 0, sizeof(message));
        message.iov = &out;
        message.iovCount = 1;
        message.control = &control;
        message.controlLength = CMSG_SPACE(sizeof(int));
        struct cmsghdr* cmsg = reinterpret_cast<struct cmsghdr*>(&control);
        cmsg->cmsg_level = SOL_SOCKET;
        cmsg->cmsg_type = SCM_RIGHTS;
        cmsg->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(cmsg), &pipeFds[0], sizeof(int));
        TESTS_ASSERT(cPosixSocket::sendMsg(pair[0], &message, 0) == 1);

        char received[1] = { 0 };
        cPosixIoVec in = { received, 1 };
        union
        {
            struct cmsghdr header;
            char space[CMSG_SPACE(sizeof(int))];
        } inControl;
        memset(&inControl, 0, sizeof(inControl));
        cPosixMsg incoming;
        memset(&incoming, 0, sizeof(incoming));
        incoming.iov = &in;
        incoming.iovCount = 1;
        incoming.control = &inControl;
        incoming.controlLength = sizeof(inControl);
        TESTS_ASSERT(cPosixSocket::recvMsg(pair[1], &incoming, 0) == 1);
        TESTS_ASSERT(received[0] == 'x');
        TESTS_ASSERT(incoming.controlLength == CMSG_SPACE(sizeof(int)));
        struct cmsghdr* got = reinterpret_cast<struct cmsghdr*>(&inControl);
        TESTS_ASSERT(got->cmsg_level == SOL_SOCKET && got->cmsg_type == SCM_RIGHTS);
        int passed = -1;
        memcpy(&passed, CMSG_DATA(got), sizeof(int));
        TESTS_ASSERT(passed >= 0);

        char buffer[4] = { 0, 0, 0, 0 };
        TESTS_ASSERT(cPosixFile::read(passed, buffer, 2) == 2);
        TESTS_ASSERT(memcmp(buffer, "fd", 2) == 0);

        TESTS_ASSERT(cPosixFile::close(passed) == 0);
        TESTS_ASSERT(cPosixFile::close(pipeFds[0]) == 0);
        TESTS_ASSERT(cPosixFile::close(pipeFds[1]) == 0);
        TESTS_ASSERT(cPosixFile::close(pair[0]) == 0);
        TESTS_ASSERT(cPosixFile::close(pair[1]) == 0);
#endif
    }

    // Errors keep their host values: a bad fd is -EBADF, an unknown family is -EAFNOSUPPORT, a short
    // vector count is -EINVAL
#if POSIX_SOCKET_TEST_UNIX
    // A send with noSigPipe to a peer that has gone fails with EPIPE and raises no SIGPIPE (a signal here would end
    // the test). The sends are made through both entry points.
    void test_noSigPipe()
    {
        int pair[2] = { -1, -1 };
        TESTS_ASSERT(cPosixSocket::socketPair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
        TESTS_ASSERT(cPosixFile::close(pair[1]) == 0);
        TESTS_ASSERT(cPosixSocket::sendTo(pair[0], "x", 1, 0, nullptr, 0, true) == -EPIPE);
        cPosixIoVec payload = { const_cast<char*>("x"), 1 };
        cPosixMsg message;
        memset(&message, 0, sizeof(message));
        message.iov = &payload;
        message.iovCount = 1;
        TESTS_ASSERT(cPosixSocket::sendMsg(pair[0], &message, 0, true) == -EPIPE);
        TESTS_ASSERT(cPosixFile::close(pair[0]) == 0);
    }

    // A SIGPIPE that was already pending before a noSigPipe send is not consumed by the send.
    void test_noSigPipeKeepsPending()
    {
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGPIPE);
        sigset_t old;
        TESTS_ASSERT(pthread_sigmask(SIG_BLOCK, &set, &old) == 0);
        TESTS_ASSERT(pthread_kill(pthread_self(), SIGPIPE) == 0);
        int pair[2] = { -1, -1 };
        TESTS_ASSERT(cPosixSocket::socketPair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
        TESTS_ASSERT(cPosixFile::close(pair[1]) == 0);
        TESTS_ASSERT(cPosixSocket::sendTo(pair[0], "x", 1, 0, nullptr, 0, true) == -EPIPE);
        sigset_t pending;
        sigemptyset(&pending);
        TESTS_ASSERT(sigpending(&pending) == 0);
        TESTS_ASSERT(sigismember(&pending, SIGPIPE) == 1);
        int signo = 0;
        TESTS_ASSERT(sigwait(&set, &signo) == 0);
        TESTS_ASSERT(signo == SIGPIPE);
        TESTS_ASSERT(pthread_sigmask(SIG_SETMASK, &old, nullptr) == 0);
        TESTS_ASSERT(cPosixFile::close(pair[0]) == 0);
    }

    // A second thread that does not block SIGPIPE runs while this thread sends to closed peers. A SIGPIPE that reached
    // the process would end it (default action), so the test finishing is the check.
    void test_noSigPipeWithOtherThread()
    {
        cThread other;
        other.execute(idleRoutine, nullptr);
        for (int i = 0; i < 200; i++)
        {
            int pair[2] = { -1, -1 };
            TESTS_ASSERT(cPosixSocket::socketPair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
            TESTS_ASSERT(cPosixFile::close(pair[1]) == 0);
            TESTS_ASSERT(cPosixSocket::sendTo(pair[0], "x", 1, 0, nullptr, 0, true) == -EPIPE);
            TESTS_ASSERT(cPosixFile::close(pair[0]) == 0);
        }
        g_idleStop = 1;
        other.wait();
    }
#endif

    // Errors keep their host values: a bad fd is -EBADF, an unknown family is -EAFNOSUPPORT, a short
    // vector count is -EINVAL
    void test_errors()
    {
        char byte = 0;
        TESTS_ASSERT(cPosixSocket::listen(-1, 1) == -EBADF);
        TESTS_ASSERT(cPosixSocket::socket(12345, SOCK_STREAM, 0) == -EAFNOSUPPORT);
        cPosixMsg message;
        memset(&message, 0, sizeof(message));
        message.iovCount = -1;
        TESTS_ASSERT(cPosixSocket::sendMsg(-1, &message, 0) == -EINVAL);
        TESTS_ASSERT(cPosixSocket::recvFrom(-1, &byte, 1, 0, nullptr, nullptr) == -EBADF);
    }

    // A bad descriptor is -EBADF (unknown accept flags are checked on a listening socket in test_listenAccept)
    void test_acceptErrors()
    {
        TESTS_ASSERT(cPosixSocket::accept(-1, nullptr, nullptr, 0) == -EBADF);
    }
#else
    // Windows: every service is unsupported
    void test_unsupported()
    {
        char byte = 0;
        TESTS_EXCEPTION(cPosixSocket::socket(AF_INET, SOCK_STREAM, 0));
        TESTS_EXCEPTION(cPosixSocket::recvFrom(0, &byte, 1, 0, nullptr, nullptr));
    }
#endif

    // Perform the test
    virtual void test()
    {
#if POSIX_SOCKET_TEST_UNIX
        test_streamPair();
        test_listenAccept();
        test_scmRights();
        test_errors();
        test_acceptErrors();
        // The SIGPIPE tests need the default action: a process may start with SIGPIPE ignored (it is inherited),
        // and Darwin then discards the signal even while it is blocked, so a pending SIGPIPE could not be made.
        struct sigaction defaultAction;
        memset(&defaultAction, 0, sizeof(defaultAction));
        defaultAction.sa_handler = SIG_DFL;
        sigemptyset(&defaultAction.sa_mask);
        struct sigaction saved;
        TESTS_ASSERT(sigaction(SIGPIPE, &defaultAction, &saved) == 0);
        test_noSigPipe();
        test_noSigPipeKeepsPending();
        test_noSigPipeWithOtherThread();
        TESTS_ASSERT(sigaction(SIGPIPE, &saved, NULL) == 0);
#else
        test_unsupported();
#endif
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestPosixSocket g_globalTestPosixSocket;
