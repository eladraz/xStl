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
 * @file networkOperation.cpp
 * @brief Bounded, cancellable name resolution and connection setup.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/stream/networkOperation.h"
#include "xStl/os/atomic.h"
#include "xStl/os/os.h"
#include "xStl/os/thread.h"
#include "xStl/data/smartptr.h"

namespace
{
    // A system lookup may outlive a cancelled request. Keep ownership separate
    // from the caller and bound the number of outstanding resolver threads.
    volatile int32 activeResolvers = 0;
    const int32 MAX_RESOLVERS = 16;

    /**
     * @brief Lookup data shared by the waiting caller and the resolver.
     *
     * The worker owns a reference even after a timeout releases the caller.
     * Publish ready only after the address list is complete. A failed
     * lookup leaves the list empty for the caller to inspect.
     */
    struct Resolution
    {
        cString host;
        uint16 port;
        cArray<cSocketStream::TcpAddress> addresses;
        volatile uint32 ready;

        Resolution(const cString& name, uint16 service) :
            host(name), port(service), ready(0) {}

        static void* resolve(void* argument)
        {
            cSmartPtr<Resolution>* owner = static_cast<cSmartPtr<Resolution>*>(argument);
            Resolution& query = **owner;
            XSTL_TRY
            {
                cSocketStream::resolveTcp(query.host, query.port, query.addresses);
            }
            XSTL_CATCH_ALL {}
            cAtomic::store(&query.ready, uint32(1));
            delete owner;
            cAtomic::addFetch(&activeResolvers, int32(-1));
            return NULL;
        }
    };
}

cNetworkOperation::cNetworkOperation() : m_cancelled(0), m_deadline(0) {}

void cNetworkOperation::begin(uint32 timeoutMs)
{
    m_deadline = cOS::getMonotonicNanoseconds() + uint64(timeoutMs) * 1000000;
}

void cNetworkOperation::cancel()
{
    cAtomic::store(&m_cancelled, uint32(1));
    m_poller.wakeup();
}

int32 cNetworkOperation::remaining() const
{
    if (cAtomic::load(&m_cancelled)) XSTL_THROW(cException, CANCELLED);
    uint64 now = cOS::getMonotonicNanoseconds();
    if (now >= m_deadline) XSTL_THROW(cException, TIMEOUT);
    // Round up so a positive fraction of a millisecond still requests a
    // blocking wait. Long deadlines are split across signed poll timeouts.
    uint64 ms = (m_deadline - now + 999999) / 1000000;
    return ms > 0x7fffffff ? 0x7fffffff : int32(ms);
}

void cNetworkOperation::wait(cSocketStream& socket, bool writing)
{
    cArray<cPollerReady> ready;
    // Registration lasts for one readiness wait. Remove it even when
    // remaining() throws, since the next connection can reuse this poller.
    m_poller.add(socket, writing ? cPoller::INTEREST_WRITE : cPoller::INTEREST_READ);
    XSTL_TRY
    {
        while (m_poller.wait(remaining(), ready) != cPoller::RESULT_READY) {}
        remaining();
    }
    XSTL_CATCH_ALL
    {
        m_poller.remove(socket);
        XSTL_RETHROW;
    }
    m_poller.remove(socket);
}

cUniquePtr<cSocketStream> cNetworkOperation::connect(const cString& host, uint16 port,
                                                     cAddressFilter* filter,
                                                     cSocketStream::TcpAddress* peer)
{
    remaining();
    cSmartPtr<Resolution> result(new Resolution(host, port));
    cThread worker;
    cSmartPtr<Resolution>* owner = new cSmartPtr<Resolution>(result);
    XSTL_TRY
    {
        if (cAtomic::addFetch(&activeResolvers, int32(1)) > MAX_RESOLVERS ||
            worker.tryExecute(Resolution::resolve, owner) != 0)
            XSTL_THROW(cException, RESOLUTION);
    }
    XSTL_CATCH_ALL
    {
        cAtomic::addFetch(&activeResolvers, int32(-1));
        delete owner;
        XSTL_RETHROW;
    }
    // System name resolution does not participate in the socket poller.
    // Check the deadline and cancellation between short sleeps.
    while (!cAtomic::load(&result->ready))
    {
        int32 ms = remaining();
        cOS::sleepMillisecond(ms > 2 ? 2 : ms);
    }
    worker.wait();
    remaining();
    if (!result->addresses.getSize()) XSTL_THROW(cException, RESOLUTION);
    bool attempted = false;
    for (uint i = 0; i < result->addresses.getSize(); ++i)
    {
        remaining();
        const cSocketStream::TcpAddress& node = result->addresses[i];
        if (filter && !filter->allows(node)) continue;
        attempted = true;
        if (peer) *peer = node;
        cUniquePtr<cSocketStream> socket(new cSocketStream);
        XSTL_TRY
        {
            socket->create(IPPROTO_TCP, SOCK_STREAM, node.address.ss_family, false);
            socket->setNonBlocking(true);
            if (socket->startConnect(reinterpret_cast<const SOCKADDR*>(&node.address), node.length)) return socket;
            wait(*socket, true);
            if (socket->finishConnect()) return socket;
        }
        XSTL_CATCH(cSocketException&) { continue; }
    }
    XSTL_THROW(cException, attempted ? CONNECTION : REFUSED);
}
