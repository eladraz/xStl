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
 * test_poller.cpp
 *
 * cPoller over cSocketStream: a 1 MB two-way echo driven by one non-blocking poll loop,
 * timeouts, wake-up from another thread and with a ready socket, the context round trip,
 * the bookkeeping errors, peer close, and raw descriptors (pipes, Unix only).
 *
 * Sockets are AF_UNIX path sockets (TCP loopback where XSTL_HAS_UNIX_SOCKETS is not
 * defined). Socket files live under TMPDIR (Unix) or TEMP (Windows), or /tmp, and are
 * removed by the test.
 */

// System headers come first: xStl/types.h defines the 'uint' macro.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(WIN32) && !defined(_WIN32) && !defined(_WIN32_WCE)
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/file.h"
#include "xStl/os/thread.h"
#include "xStl/os/poller.h"
#include "xStl/stream/socketAddr.h"
#include "xStl/stream/socketStream.h"
#include "xStl/except/exception.h"
#include "tests.h"

#if defined(XSTL_LINUX) || defined(XSTL_WINDOWS)

#define POLLER_TOTAL   (1024 * 1024)
#define POLLER_CHUNK   (16 * 1024)
#define POLLER_OUTBOX  (64 * 1024)
#define POLLER_WAIT_MS (5000)

namespace {

// The byte at position 'index' of the test pattern
uint8 patternByte(uint64 index)
{
    return (uint8)((index * 31) ^ (index >> 8) ^ 0x5A);
}

// Fill 'buffer' with the pattern starting at 'offset'
void fillPattern(uint8* buffer, uint64 offset, uint64 length)
{
    for (uint64 i = 0; i < length; i++)
    {
        buffer[i] = patternByte(offset + i);
    }
}

// True when 'socket' is in the ready list with one of the 'bits'
bool isReady(const cArray<cPollerReady>& ready, const cSocketStream* socket, uint32 bits)
{
    for (uint32 i = 0; i < ready.getSize(); i++)
    {
        if (ready[i].socket == socket && (ready[i].events & bits) != 0)
        {
            return true;
        }
    }
    return false;
}

// A unique socket path in the temporary directory; the file is removed on scope exit
class cTempSocketPath {
public:
    explicit cTempSocketPath(const char* tag)
    {
#if defined(XSTL_WINDOWS)
        const char* dir = getenv("TEMP");
        const char* separator = "\\";
        const char* fallback = ".";
        const unsigned long long owner = 0;
#else
        const char* dir = getenv("TMPDIR");
        const char* separator = "/";
        const char* fallback = "/tmp";
        const unsigned long long owner = (unsigned long long)getpid();
#endif
        if (dir == NULL || dir[0] == 0)
        {
            dir = fallback;
        }
        snprintf(m_path, sizeof(m_path), "%s%sxstl_pl_%s_%llu_%llu.sock", dir, separator,
                 tag, owner, (unsigned long long)cOS::getMonotonicNanoseconds());
    }
    ~cTempSocketPath() { cFile::deleteFile(cString(m_path)); }
    cString str() const { return cString(m_path); }

private:
    char m_path[256];
};

// The address of a test listener: a path when AF_UNIX is available, else TCP loopback
#if defined(XSTL_HAS_UNIX_SOCKETS)
#define POLLER_TEST_ADDRESS(name, path) cSockAddrUn name(path)
#else
#define POLLER_TEST_ADDRESS(name, path) \
    cSockAddrIn name(cString("127.0.0.1"), \
                     (WORD)(20000 + (uint32)(cOS::getMonotonicNanoseconds() % 20000)))
#endif

// A listener bound to 'addr' and a connected pair (the server end accepted)
void makePair(const cSockAddr& addr, cSocketStream& listener,
              cSocketStream& client, cSocketStream& server)
{
    listener.create(addr);
    listener.bind(addr);
    listener.listen();
    client.create(addr);
    client.connect(addr);
    // The connection waits in the backlog, so the accept does not wait
    TESTS_ASSERT(listener.tryAccept(server));
}

// Thread routine: wake the poller after a short delay
void* wakeRoutine(void* argument)
{
    cOS::sleepMillisecond(50);
    ((cPoller*)argument)->wakeup();
    return NULL;
}

} // namespace

class cTestPoller : public cTestObject {
public:
    // A 1 MB echo in both directions over a socket pair, driven by one non-blocking
    // poll loop: the client writes and reads, the server reads into an outbox and
    // writes it back
    void test_echoOneMegabyte()
    {
        cTempSocketPath path("echo");
        POLLER_TEST_ADDRESS(addr, path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);
        client.setNonBlocking(true);
        server.setNonBlocking(true);

        cPoller poller;
        poller.add(client, cPoller::INTEREST_READ);
        poller.add(server, cPoller::INTEREST_READ);

        uint8 txBuf[POLLER_CHUNK];
        uint8 rxBuf[POLLER_CHUNK];
        uint8 srvBuf[POLLER_CHUNK];
        uint64 sent = 0;
        uint64 received = 0;
        cArray<uint8> outbox;
        cArray<cPollerReady> ready;

        while (received < POLLER_TOTAL)
        {
            // Interest follows the state: the client writes until everything is sent;
            // the server reads while its outbox has room
            uint32 clientInterest = cPoller::INTEREST_READ;
            if (sent < POLLER_TOTAL)
            {
                clientInterest |= cPoller::INTEREST_WRITE;
            }
            uint32 serverInterest = 0;
            if (outbox.getSize() < POLLER_OUTBOX)
            {
                serverInterest |= cPoller::INTEREST_READ;
            }
            if (!outbox.isEmpty())
            {
                serverInterest |= cPoller::INTEREST_WRITE;
            }
            poller.modify(client, clientInterest);
            poller.modify(server, serverInterest);

            cPoller::WaitStatus status = poller.wait(POLLER_WAIT_MS, ready);
            TESTS_ASSERT(status == cPoller::RESULT_READY || status == cPoller::RESULT_INTERRUPTED);
            if (status != cPoller::RESULT_READY)
            {
                continue;
            }

            if (isReady(ready, &client, cPoller::READY_WRITE) && sent < POLLER_TOTAL)
            {
                uint64 n = POLLER_TOTAL - sent;
                if (n > POLLER_CHUNK)
                {
                    n = POLLER_CHUNK;
                }
                fillPattern(txBuf, sent, n);
                int64 written = client.send(txBuf, n);
                if (written > 0)
                {
                    sent += (uint64)written;
                }
                else
                {
                    TESTS_ASSERT(written == cSocketStream::IO_WOULD_BLOCK);
                }
            }

            if (isReady(ready, &client, cPoller::READY_READ))
            {
                int64 count = client.receive(rxBuf, sizeof(rxBuf));
                TESTS_ASSERT(count != 0);   // the server never closes early
                if (count > 0)
                {
                    for (int64 k = 0; k < count; k++)
                    {
                        TESTS_ASSERT(rxBuf[k] == patternByte(received + (uint64)k));
                    }
                    received += (uint64)count;
                }
                else
                {
                    TESTS_ASSERT(count == cSocketStream::IO_WOULD_BLOCK);
                }
            }

            if (isReady(ready, &server, cPoller::READY_READ) &&
                outbox.getSize() < POLLER_OUTBOX)
            {
                uint64 room = POLLER_OUTBOX - outbox.getSize();
                uint64 n = (room < sizeof(srvBuf)) ? room : sizeof(srvBuf);
                int64 count = server.receive(srvBuf, n);
                TESTS_ASSERT(count != 0);
                if (count > 0)
                {
                    for (int64 k = 0; k < count; k++)
                    {
                        outbox.append(srvBuf[k]);
                    }
                }
                else
                {
                    TESTS_ASSERT(count == cSocketStream::IO_WOULD_BLOCK);
                }
            }

            if (isReady(ready, &server, cPoller::READY_WRITE) && !outbox.isEmpty())
            {
                int64 written = server.send(outbox.getBuffer(), outbox.getSize());
                if (written > 0)
                {
                    outbox.remove(0, (uint32)written);
                }
                else
                {
                    TESTS_ASSERT(written == cSocketStream::IO_WOULD_BLOCK);
                }
            }
        }

        TESTS_ASSERT(sent == POLLER_TOTAL);
        TESTS_ASSERT(outbox.isEmpty());

        // Peer close: the server sees the socket readable and receive() returns 0
        poller.remove(client);
        client.close();
        poller.modify(server, cPoller::INTEREST_READ);
        TESTS_ASSERT(poller.wait(POLLER_WAIT_MS, ready) == cPoller::RESULT_READY);
        TESTS_ASSERT(isReady(ready, &server, cPoller::READY_READ));
        TESTS_ASSERT(server.receive(srvBuf, sizeof(srvBuf)) == 0);
        TESTS_ASSERT(server.isEOS());
    }

    // An empty poll times out after about 100 ms; a connection makes the listener
    // ready at once, with the context and the socket returned
    void test_timeoutAndContext()
    {
        cTempSocketPath path("timeout");
        POLLER_TEST_ADDRESS(addr, path.str());
        cSocketStream listener;
        listener.create(addr);
        listener.bind(addr);
        listener.listen();

        int marker = 7;
        cPoller poller;
        poller.add(listener, cPoller::INTEREST_READ, &marker);
        cArray<cPollerReady> ready;

        uint64 start = cOS::getMonotonicNanoseconds();
        cPoller::WaitStatus status = poller.wait(100, ready);
        uint64 elapsed = cOS::getMonotonicNanoseconds() - start;
        TESTS_ASSERT(status == cPoller::RESULT_TIMEOUT);
        TESTS_ASSERT(ready.isEmpty());
        TESTS_ASSERT(elapsed >= 90ULL * 1000000ULL);
        TESTS_ASSERT(elapsed < 5000ULL * 1000000ULL);

        cSocketStream client;
        client.create(addr);
        client.connect(addr);
        start = cOS::getMonotonicNanoseconds();
        status = poller.wait(POLLER_WAIT_MS, ready);
        elapsed = cOS::getMonotonicNanoseconds() - start;
        TESTS_ASSERT(status == cPoller::RESULT_READY);
        TESTS_ASSERT(ready.getSize() == 1);
        TESTS_ASSERT(ready[0].context == &marker);
        TESTS_ASSERT(ready[0].socket == &listener);
#if defined(XSTL_WINDOWS)
        TESTS_ASSERT(ready[0].descriptor == -1);
#else
        TESTS_ASSERT(ready[0].descriptor == (int)listener.getHandler());
#endif
        TESTS_ASSERT(isReady(ready, &listener, cPoller::READY_READ));
        TESTS_ASSERT(elapsed < 1000ULL * 1000000ULL);
    }

    // wakeup() from a second thread ends a long wait with RESULT_WOKEN and nothing ready
    void test_wakeupFromThread()
    {
        cPoller poller;
        cArray<cPollerReady> ready;
        cThread worker;
        worker.execute((ThreadRoutine)wakeRoutine, &poller);
        cPoller::WaitStatus status = poller.wait(POLLER_WAIT_MS, ready);
        worker.wait();
        TESTS_ASSERT(status == cPoller::RESULT_WOKEN);
        TESTS_ASSERT(ready.isEmpty());
    }

    // A wake-up with a socket that is ready: RESULT_READY, and the wake-up is consumed,
    // so the next empty poll times out
    void test_wakeupWithReadySocket()
    {
        cTempSocketPath path("wake");
        POLLER_TEST_ADDRESS(addr, path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);

        cPoller poller;
        poller.add(server, cPoller::INTEREST_READ);
        client.send("w", 1);
        poller.wakeup();
        poller.wakeup();   // several calls coalesce

        cArray<cPollerReady> ready;
        TESTS_ASSERT(poller.wait(POLLER_WAIT_MS, ready) == cPoller::RESULT_READY);
        TESTS_ASSERT(isReady(ready, &server, cPoller::READY_READ));
        char byte = 0;
        TESTS_ASSERT(server.receive(&byte, 1) == 1);
        TESTS_ASSERT(byte == 'w');

        TESTS_ASSERT(poller.wait(0, ready) == cPoller::RESULT_TIMEOUT);
        TESTS_ASSERT(ready.isEmpty());
    }

    // A peer that closes makes the socket readable, and the next receive reports it
    void test_peerCloseReported()
    {
        cTempSocketPath path("close");
        POLLER_TEST_ADDRESS(addr, path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);
        server.setNonBlocking(true);

        cPoller poller;
        poller.add(server, cPoller::INTEREST_READ);
        client.close();
        cArray<cPollerReady> ready;
        TESTS_ASSERT(poller.wait(POLLER_WAIT_MS, ready) == cPoller::RESULT_READY);
        TESTS_ASSERT(isReady(ready, &server, cPoller::READY_READ));
        char buffer[8];
        TESTS_ASSERT(server.receive(buffer, sizeof(buffer)) == 0);
    }

    // Registration rules: duplicates, closed sockets, unknown sockets and unknown bits
    // throw; remove reports whether the socket was registered
    void test_bookkeepingErrors()
    {
        cTempSocketPath path("book");
        POLLER_TEST_ADDRESS(addr, path.str());
        cSocketStream listener, client, server;
        makePair(addr, listener, client, server);

        cPoller poller;
        TESTS_ASSERT(poller.getCount() == 0);
        poller.add(listener, cPoller::INTEREST_READ);
        TESTS_EXCEPTION(poller.add(listener, cPoller::INTEREST_READ));
        TESTS_EXCEPTION(poller.modify(client, cPoller::INTEREST_READ));
        TESTS_EXCEPTION(poller.add(client, 0x8));
        cSocketStream closed;
        TESTS_EXCEPTION(poller.add(closed, cPoller::INTEREST_READ));
        TESTS_ASSERT(poller.getCount() == 1);

        poller.modify(listener, cPoller::INTEREST_WRITE);
        TESTS_EXCEPTION(poller.modify(listener, 0x8));
        TESTS_ASSERT(poller.remove(listener));
        TESTS_ASSERT(!poller.remove(listener));
        TESTS_ASSERT(poller.getCount() == 0);
    }

#if defined(XSTL_HAS_POLL_DESCRIPTORS)
    // A raw pipe descriptor: nothing ready, then a byte makes it readable with no socket
    void test_pipeDescriptor()
    {
        int fds[2];
        TESTS_ASSERT(pipe(fds) == 0);

        int marker = 11;
        cPoller poller;
        poller.addDescriptor(fds[0], cPoller::INTEREST_READ, &marker);
        TESTS_EXCEPTION(poller.addDescriptor(fds[0], cPoller::INTEREST_READ));
        TESTS_EXCEPTION(poller.addDescriptor(-1, cPoller::INTEREST_READ));
        TESTS_EXCEPTION(poller.modifyDescriptor(fds[1], cPoller::INTEREST_READ));

        cArray<cPollerReady> ready;
        TESTS_ASSERT(poller.wait(0, ready) == cPoller::RESULT_TIMEOUT);
        TESTS_ASSERT(::write(fds[1], "p", 1) == 1);
        TESTS_ASSERT(poller.wait(POLLER_WAIT_MS, ready) == cPoller::RESULT_READY);
        TESTS_ASSERT(ready.getSize() == 1);
        TESTS_ASSERT(ready[0].socket == NULL);
        TESTS_ASSERT(ready[0].descriptor == fds[0]);
        TESTS_ASSERT(ready[0].context == &marker);
        TESTS_ASSERT((ready[0].events & cPoller::READY_READ) != 0);

        TESTS_ASSERT(poller.removeDescriptor(fds[0]));
        TESTS_ASSERT(!poller.removeDescriptor(fds[0]));
        TESTS_ASSERT(poller.getCount() == 0);
        ::close(fds[0]);
        ::close(fds[1]);
    }
#endif

    // Perform the tests
    virtual void test()
    {
        test_echoOneMegabyte();
        test_timeoutAndContext();
        test_wakeupFromThread();
        test_wakeupWithReadySocket();
        test_peerCloseReported();
        test_bookkeepingErrors();
#if defined(XSTL_HAS_POLL_DESCRIPTORS)
        test_pipeDescriptor();
#endif
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestPoller g_globalTestPoller;

#else

class cTestPoller : public cTestObject {
public:
    // The poller is Unix only for now; nothing to test here
    virtual void test() {}
    virtual cString getName() { return __FILE__; }
};

cTestPoller g_globalTestPoller;

#endif
