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


/*
 * test_socketUnix.cpp
 *
 * cSocketStream over AF_UNIX sockets (filesystem paths, and Linux abstract
 * names): create/bind/listen/accept/connect, the raw non-blocking calls
 * (receive, send, sendVector, tryAccept), peer close, close-on-exec and bad
 * addresses. The module runs wherever cSockAddrUn exists (XSTL_HAS_UNIX_SOCKETS):
 * on Windows the path tests run and the abstract-name and close-on-exec tests
 * are Unix only. Socket files live under TMPDIR (TEMP on Windows, or /tmp and
 * the current directory as fallbacks) and are removed by the test.
 */

// System headers come first: xStl/types.h defines the 'uint' macro. The POSIX
// headers do not exist on Windows (_WIN32 is defined before any header).
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/file.h"
#include "xStl/os/thread.h"
#include "xStl/os/posixFile.h"
#include "xStl/except/exception.h"
#include "xStl/stream/socketAddr.h"
#include "xStl/stream/socketStream.h"
#include "tests.h"

#if defined(XSTL_HAS_UNIX_SOCKETS)

#define SOCKETUNIX_TOTAL (5)

// An id that tells this process apart from the other test processes
long long processTag()
{
#if defined(XSTL_WINDOWS)
    return (long long)GetCurrentProcessId();
#else
    return (long long)getpid();
#endif
}

// A unique socket path in the temporary directory
class cTempSocketPath {
public:
    explicit cTempSocketPath(const char* tag)
    {
#if defined(XSTL_WINDOWS)
        const char* dir = getenv("TEMP");
        if (dir == NULL || dir[0] == 0)
        {
            dir = ".";
        }
#else
        const char* dir = getenv("TMPDIR");
        if (dir == NULL || dir[0] == 0)
        {
            dir = "/tmp";
        }
#endif
        snprintf(m_path, sizeof(m_path), "%s/xstl_su_%s_%lld_%llu.sock", dir, tag,
                 processTag(),
                 (unsigned long long)cOS::getMonotonicNanoseconds());
    }
    ~cTempSocketPath() { cFile::deleteFile(cString(m_path)); }
    cString str() const { return cString(m_path); }

private:
    char m_path[256];
};

// Shared state of the echo thread
struct cEchoArgs
{
    cSocketStream* listener;
    bool ok;
};

// Accept one connection, read SOCKETUNIX_TOTAL bytes and send them back
void* echoRoutine(void* argument)
{
    cEchoArgs* args = (cEchoArgs*)argument;
    args->ok = false;
    try
    {
        cSocketStream connection;
        cSockAddrUn peer;
        args->listener->accept(connection, peer);
        char buffer[SOCKETUNIX_TOTAL];
        connection.pipeRead(buffer, SOCKETUNIX_TOTAL);
        connection.pipeWrite(buffer, SOCKETUNIX_TOTAL);
        args->ok = true;
    }
    catch (cException&)
    {
    }
    return NULL;
}

// Read exactly 'length' bytes with receive(), waiting on a non-blocking socket
void receiveAll(cSocketStream& socket, uint8* buffer, uint64 length)
{
    uint64 done = 0;
    while (done < length)
    {
        int64 count = socket.receive(buffer + done, length - done);
        TESTS_ASSERT(count != 0);
        if (count == cSocketStream::IO_WOULD_BLOCK)
        {
            cOS::sleepMillisecond(1);
            continue;
        }
        done += (uint64)count;
    }
}

// A listener bound to 'addr' and a connected pair (server end accepted)
void makePair(const cSockAddrUn& addr, cSocketStream& listener,
              cSocketStream& client, cSocketStream& server)
{
    listener.create(addr);
    listener.bind(addr);
    listener.listen();
    client.create(addr);
    client.connect(addr);
    cSockAddrUn peer;
    listener.accept(server, peer);
}

class cTestSocketUnix : public cTestObject
{
public:
    void test_pathEcho()
    {
        cTempSocketPath path("echo");
        cSockAddrUn addr(path.str());
        cSocketStream listener;
        listener.create(addr);
        listener.bind(addr);
        listener.listen();

        cEchoArgs args;
        args.listener = &listener;
        args.ok = false;
        cThread worker;
        worker.execute((ThreadRoutine)echoRoutine, &args);

        cSocketStream client;
        client.create(addr);
        client.connect(addr);
        const char message[SOCKETUNIX_TOTAL] = {'x', 'g', '1', 'b', '!'};
        client.pipeWrite(message, SOCKETUNIX_TOTAL);
        char reply[SOCKETUNIX_TOTAL];
        client.pipeRead(reply, SOCKETUNIX_TOTAL);
        TESTS_ASSERT(memcmp(reply, message, SOCKETUNIX_TOTAL) == 0);

        worker.wait();
        TESTS_ASSERT(args.ok);
        TESTS_ASSERT(client.isOpen());
        TESTS_ASSERT(listener.isOpen());
    }

    void test_receiveWouldBlock()
    {
        cTempSocketPath path("nonblock");
        cSockAddrUn addr(path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);

        server.setNonBlocking(true);
        uint8 buffer[16];
        TESTS_ASSERT_EQUAL(server.receive(buffer, sizeof(buffer)),
                           cSocketStream::IO_WOULD_BLOCK);

        // Data arrives, then the call returns it at once
        client.send("ab", 2);
        receiveAll(server, buffer, 2);
        TESTS_ASSERT(buffer[0] == 'a' && buffer[1] == 'b');
    }

    void test_peerClose()
    {
        cTempSocketPath path("close");
        cSockAddrUn addr(path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);

        TESTS_ASSERT(!server.isEOS());
        client.close();
        uint8 buffer[4];
        TESTS_ASSERT_EQUAL(server.receive(buffer, sizeof(buffer)), 0);
        TESTS_ASSERT(server.isEOS());
    }

    void test_sendVector()
    {
        cTempSocketPath path("writev");
        cSockAddrUn addr(path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);

        const char first[] = "one";
        const char second[] = "two";
        const char third[] = "three";
        cPosixIoVec iov[3];
        iov[0].base = (void*)first;
        iov[0].length = 3;
        iov[1].base = (void*)second;
        iov[1].length = 3;
        iov[2].base = (void*)third;
        iov[2].length = 5;
        TESTS_ASSERT_EQUAL(client.sendVector(iov, 3), 11);

        uint8 buffer[11];
        receiveAll(server, buffer, sizeof(buffer));
        TESTS_ASSERT(memcmp(buffer, "onetwothree", 11) == 0);

        TESTS_EXCEPTION(client.sendVector(iov, cPosixFile::MAX_IOVECS + 1));
    }

    void test_tryAcceptNothingPending()
    {
        cTempSocketPath path("try");
        cSockAddrUn addr(path.str());
        cSocketStream listener;
        listener.create(addr);
        listener.bind(addr);
        listener.listen();
        listener.setNonBlocking(true);

        cSocketStream server;
        TESTS_ASSERT(!listener.tryAccept(server));
        TESTS_ASSERT(!server.isOpen());

        cSocketStream client;
        client.create(addr);
        client.connect(addr);
        TESTS_ASSERT(listener.tryAccept(server));
        TESTS_ASSERT(server.isOpen());
    }

    void test_closeOnExec()
    {
#if !defined(XSTL_WINDOWS)
        cTempSocketPath path("cloexec");
        cSockAddrUn addr(path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);

        cSocketStream* sockets[3] = {&listener, &client, &server};
        for (int i = 0; i < 3; i++)
        {
            int flags = fcntl(sockets[i]->getHandler(), F_GETFD);
            TESTS_ASSERT(flags >= 0 && (flags & FD_CLOEXEC) != 0);
        }

        client.setCloseOnExec(false);
        TESTS_ASSERT((fcntl(client.getHandler(), F_GETFD) & FD_CLOEXEC) == 0);
        client.setCloseOnExec(true);
        TESTS_ASSERT((fcntl(client.getHandler(), F_GETFD) & FD_CLOEXEC) != 0);
#endif
    }

    void test_badAddressesThrow()
    {
        // The path limit is sizeof(sun_path) - 1 characters
        cString tooLong;
        for (int i = 0; i < 200; i++)
        {
            tooLong << cString("p");
        }
        TESTS_EXCEPTION((void)cSockAddrUn(tooLong));
        TESTS_EXCEPTION((void)cSockAddrUn(cString("")));

        // Operations on a socket that was never created
        cSocketStream closed;
        uint8 buffer[1];
        TESTS_EXCEPTION(closed.receive(buffer, 1));
        TESTS_EXCEPTION(closed.send(buffer, 1));
        TESTS_EXCEPTION(closed.setNonBlocking(true));
    }

    void test_abstractEcho()
    {
#if defined(XSTL_HAS_ABSTRACT_UNIX_SOCKETS)
        cString name("xstl-socketunix-");
        name << cString((int32)processTag());
        cSockAddrUn addr = cSockAddrUn::abstractName(name);
        TESTS_ASSERT(addr.isAbstract());
        TESTS_ASSERT(addr.getPath() == name);

        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);
        client.send("abs", 3);
        uint8 buffer[3];
        receiveAll(server, buffer, 3);
        TESTS_ASSERT(memcmp(buffer, "abs", 3) == 0);

        // The same abstract name cannot be bound twice
        cSocketStream second;
        second.create(addr);
        TESTS_EXCEPTION(second.bind(addr));
#endif
    }

    // Perform the tests
    virtual void test()
    {
        test_pathEcho();
        test_receiveWouldBlock();
        test_peerClose();
        test_sendVector();
        test_tryAcceptNothingPending();
        test_closeOnExec();
        test_badAddressesThrow();
        test_abstractEcho();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestSocketUnix g_globalTestSocketUnix;

#else

class cTestSocketUnix : public cTestObject {
public:
    // AF_UNIX sockets are not available here; nothing to test
    virtual void test() {}
    virtual cString getName() { return __FILE__; }
};

cTestSocketUnix g_globalTestSocketUnix;

#endif
