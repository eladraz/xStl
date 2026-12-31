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

#ifndef __TBA_STL_STREAM_NETWORKOPERATION_H
#define __TBA_STL_STREAM_NETWORKOPERATION_H

/**
 * @addtogroup xstl_stream
 * @{
 */

/**
 * @file networkOperation.h
 * @brief Shared deadline and cancellation for TCP, TLS and HTTP.
 *
 * @details Available with XSTL_TLS. Start the deadline before connecting.
 *    The resolver, connection attempts and subsequent I/O all consume
 *    the same millisecond budget.
 *
 * @author Elad Raz
 */

#if defined(XSTL_TLS) && XSTL_TLS

#include "xStl/os/poller.h"
#include "xStl/data/uniquePtr.h"

/**
 * @brief Caller policy over resolved addresses.
 *
 * connect() shows each address to the filter immediately before it connects
 * to that same address. No second name lookup separates the decision from
 * the connection, so a changing DNS answer cannot avoid the filter.
 */
class cAddressFilter
{
public:
    virtual ~cAddressFilter() {}

    /**
     * @brief Decide whether to connect to one endpoint.
     * @param address Resolved IPv4 or IPv6 endpoint.
     * @return False to skip the endpoint without contacting it.
     */
    virtual bool allows(const cSocketStream::TcpAddress& address) = 0;
};

/**
 * @brief Coordinate a sequence of nonblocking network operations.
 *
 * Use one instance per active request. Another thread can call cancel()
 * to interrupt a wait. Cancellation persists across calls to begin().
 * Create a fresh operation to resume after cancellation.
 */
class cNetworkOperation
{
public:
    /**
     * @brief Exception identifiers and cHttpResponse transport outcomes.
     */
    enum Error
    {
        SUCCESS = 0, ///< The HTTP exchange completed, regardless of HTTP status.
        CANCELLED = 4000, ///< The caller cancelled the operation.
        TIMEOUT, ///< The shared deadline expired.
        RESOLUTION, ///< No addresses were resolved or no resolver worker was available.
        CONNECTION, ///< No connection could be established.
        TLS_FAILURE, ///< TLS setup or an encrypted transfer failed.
        CERTIFICATE, ///< Server verification failed.
        TRUNCATED, ///< The peer closed before the response was complete.
        INVALID_REQUEST, ///< A request field failed validation.
        INVALID_RESPONSE, ///< The response syntax or framing was invalid.
        TOO_LARGE, ///< A response limit or numeric range was exceeded.
        ENCODING, ///< The transfer or content encoding is unsupported.
        IO_ERROR, ///< An unclassified I/O failure occurred.
        REFUSED ///< The address filter refused every resolved address.
    };


    /**
     * @brief Create an uncancelled operation. Call begin() before use.
     */
    cNetworkOperation();

    /**
     * @brief Set a new deadline on the monotonic clock.
     * @param timeoutMs Milliseconds from now. Zero expires immediately.
     *    Starting a new deadline preserves any previous cancellation.
     */
    void begin(uint32 timeoutMs);

    /**
     * @brief Mark the operation cancelled and wake a pending socket wait.
     */
    void cancel();

    /**
     * @brief Check for cancellation and compute the remaining wait time.
     * @return Milliseconds rounded up and capped at the largest signed
     *    32-bit value.
     * @throws cException With CANCELLED or TIMEOUT if execution must stop.
     */
    int32 remaining() const;

    /**
     * @brief Wait for socket readiness within the active deadline.
     * @param socket Open socket to monitor for this wait.
     * @param writing True for write readiness, false for read readiness.
     * @throws cException On cancellation, timeout or a poller error.
     */
    void wait(cSocketStream& socket, bool writing);

    /**
     * @brief Resolve a host and try its TCP endpoints in resolver order.
     *
     * A system lookup can finish after the caller times out or cancels.
     * At most 16 such lookups may run concurrently across all operations.
     *
     * @param host Host name or unbracketed address without a port.
     * @param port TCP service port in host byte order.
     * @param filter Optional policy asked about each address before it is
     *    tried. The pointer is used only during this call.
     * @param peer Optional, receives the address which was connected to.
     * @return Exclusive ownership of a connected nonblocking socket.
     * @throws cException On cancellation, timeout, resolution or connection
     *    failure, or with REFUSED if the filter refused every address.
     */
    cUniquePtr<cSocketStream> connect(const cString& host, uint16 port,
                                      cAddressFilter* filter = NULL,
                                      cSocketStream::TcpAddress* peer = NULL);

private:
    volatile uint32 m_cancelled;
    uint64 m_deadline;
    cPoller m_poller;
};

#endif // XSTL_TLS

/** @} */

#endif // __TBA_STL_STREAM_NETWORKOPERATION_H
