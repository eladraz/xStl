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

#ifndef __TBA_STL_STREAM_TLSSTREAM_H
#define __TBA_STL_STREAM_TLSSTREAM_H

/**
 * @addtogroup xstl_stream
 * @{
 */

/**
 * @file tlsStream.h
 * @brief Client TLS over a connected TCP socket.
 *
 * @details Available with XSTL_TLS. Call handshake() once before transferring
 *    application data. The stream requires TLS 1.2 or later and checks the
 *    server identity with the supplied cCertStore.
 *
 * @author Elad Raz
 */

#if defined(XSTL_TLS) && XSTL_TLS

#include "xStl/os/certStore.h"
#include "xStl/stream/networkOperation.h"

/**
 * @brief Provide synchronous basicIO operations over a nonblocking TLS connection.
 *
 * The stream owns the socket and borrows its cNetworkOperation. The
 * operation must outlive the stream. All waits use its current deadline.
 * Use a new stream for each connection.
 */
class cTlsStream : public basicIO
{
public:
    /**
     * @brief Take ownership of a connected socket and enable nonblocking I/O.
     * @param socket Connected socket transferred to the stream.
     * @param operation Deadline and cancellation state shared with the caller.
     * @throws cException If the socket is missing or cannot be configured.
     */
    cTlsStream(cUniquePtr<cSocketStream> socket, cNetworkOperation& operation);

    /**
     * @brief Release the TLS session and close its socket.
     */
    ~cTlsStream();

    /**
     * @brief Negotiate TLS and verify the peer before enabling application I/O.
     *
     * @param host Server DNS name or unbracketed IP address for verification.
     *    DNS names also supply the TLS server name.
     * @param trust Trust store used to evaluate the peer's certificate chain.
     * @param http11 True to advertise HTTP/1.1 through ALPN.
     * @throws cException On repeated setup, TLS or certificate failure,
     *    cancellation or expiration of the shared deadline.
     */
    void handshake(const cString& host, const cCertStore& trust, bool http11 = false);

    /**
     * @brief Release the session and close its socket. Safe to call repeatedly.
     * An active session makes one nonblocking attempt to send close_notify.
     */
    void close();

    /**
     * @brief Test, without waiting, that an open connection has nothing to read.
     *
     * False after the handshake failed, when the peer closed or reset the
     * connection, and when it sent data which nobody has read.
     */
    bool isIdle();

    /**
     * @brief Read the peer verification result, including after a failed handshake.
     * @return The last verdict, or cCertStore::NOT_CHECKED before verification
     *    or after close().
     */
    cCertStore::Verdict certificateVerdict() const;

    /// Use little-endian byte order for the basicIO integer helpers.
    littleEndianImpl;

    /**
     * @brief Read decrypted application bytes.
     * @param buffer Writable storage for at least length bytes.
     * @param length Maximum number of bytes requested.
     * @return Bytes read, at most 16384 per call. Zero indicates an empty
     *    request, a closed stream or a clean TLS shutdown.
     * @throws cException On an inactive session, truncation, I/O error,
     *    cancellation or timeout.
     */
    virtual uint read(void* buffer, uint length);

    /**
     * @brief Send application bytes through TLS.
     * @param buffer Source bytes.
     * @param length Number of bytes available.
     * @return Bytes accepted, at most 16384 per call. Retry any remainder.
     * @throws cException On an inactive session, transfer failure,
     *    cancellation or timeout.
     */
    virtual uint write(const void* buffer, uint length);

    /**
     * @brief Complete a flush request. The stream has no separate output buffer.
     */
    virtual void flush() {}

    /**
     * @brief Check the local end-of-stream state without reading.
     * @return True after close() or a clean TLS shutdown observed by read().
     */
    virtual bool isEOS();

    /**
     * @brief Query the stream position.
     * @return No position is available.
     * @throws cException Always raises EXCEPTION_SEEK_ERROR.
     */
    virtual uint getPointer() const;

    /**
     * @brief Query the stream length.
     * @return No length is available.
     * @throws cException Always raises EXCEPTION_SEEK_ERROR.
     */
    virtual uint length() const;

    /**
     * @brief Report the preferred block size for pipeRead().
     * @return 16384 bytes.
     */
    virtual uint getPipeReadBestRequest() const { return 16384; }

    /**
     * @brief Skip forward by reading and discarding decrypted bytes.
     * @param distance Nonnegative number of bytes to discard.
     * @param method Must be basicInput::IO_SEEK_CUR.
     * @throws cException On unsupported movement, premature end or read failure.
     */
    virtual void seek(int distance, basicInput::seekMethod method);

private:
    virtual void initSeek();
    struct State;
    cUniquePtr<State> m_state;
};

#endif // XSTL_TLS

/** @} */

#endif // __TBA_STL_STREAM_TLSSTREAM_H
