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

#ifndef __TBA_STL_STREAM_HTTPCLIENT_H
#define __TBA_STL_STREAM_HTTPCLIENT_H

/**
 * @addtogroup xstl_stream
 * @{
 */

/**
 * @file httpClient.h
 * @brief Single-hop HTTP and HTTPS requests.
 *
 * @details Build with XSTL_TLS for both plain HTTP and HTTPS. A client keeps
 *    connections for its own later requests. Redirect handling belongs to
 *    the caller.
 *
 * @author Elad Raz
 */

#if defined(XSTL_TLS) && XSTL_TLS

#include "xStl/os/certStore.h"
#include "xStl/stream/networkOperation.h"

/**
 * @brief Result of one cHttpClient request.
 *
 * Check code before reading status. A complete HTTP error response such
 * as 404 still has code equal to cNetworkOperation::SUCCESS. A transport
 * error clears partial response data and retains any certificate verdict.
 */
struct cHttpResponse
{
    /**
     * @brief Initialize an empty response with no status or certificate decision.
     */
    cHttpResponse() : status(0), code(cNetworkOperation::SUCCESS), certificateVerdict(cCertStore::NOT_CHECKED) {}
    /// HTTP status code, or zero when no complete response is available.
    uint32 status;
    /// Transport and protocol result, independent of HTTP status.
    cNetworkOperation::Error code;
    /// HTTPS trust decision, or cCertStore::NOT_CHECKED for plain HTTP.
    cCertStore::Verdict certificateVerdict;
    cString error,       ///< Diagnostic text for a failed exchange.
            location,    ///< Trimmed Location field, without redirect processing.
            contentType, ///< Trimmed Content-Type field.
            headers;     ///< Original final response fields with CRLF line endings.
    /// Response bytes after removing chunk framing and decoding the content.
    cBuffer body;
};

/**
 * @brief One caller request field for cHttpClient::setHeaders().
 */
struct cHttpHeader
{
    cString name, value;
};

/**
 * @brief Issue HTTP/1.1 requests with a shared deadline per request.
 *
 * Requests advertise gzip and deflate. A response may use one content
 * coding (identity, gzip or zlib-wrapped deflate). Invalid or unsupported
 * codings yield ENCODING. Original headers describe the encoded body.
 *
 * A connection stays open after a response whose end is certain: a fully
 * read Content-Length or chunked body, or a response without a body (HEAD,
 * 204 and 304), from an HTTP/1.1 server which did not send "Connection:
 * close" and nothing after the response. Only GET and HEAD go over a kept
 * connection, and only to the same scheme, host and port. Requests with a
 * Cookie or Authorization field and requests without one use separate
 * connections. The address filter in force is asked about the address of a
 * kept connection before each use. A GET or HEAD whose kept connection
 * fails before any byte of the response arrives is sent once more on a new
 * connection.
 *
 * The client retains request preferences across calls. Before following
 * a redirect, clear or replace headers that should stay with the previous
 * origin. Use a separate client for concurrent requests.
 */
class cHttpClient
{
public:
    /// Most caller fields which setHeaders() accepts.
    static const uint32 MAX_HEADERS = 32;
    /// Most characters in the names and values of the caller fields together.
    static const uint32 MAX_HEADER_BYTES = 16384;
    /// Largest request body.
    static const uint32 MAX_BODY = 16 * 1024 * 1024;
    /// Most connections which one client keeps between requests.
    static const uint32 MAX_IDLE = 2;
    /// Longest time in milliseconds for which a kept connection is used again.
    static const uint32 MAX_IDLE_MS = 10000;
    /// Most connections which all clients of the process keep together.
    static const uint32 MAX_IDLE_TOTAL = 64;

    /**
     * @brief Create a client with no custom headers and the default text preference.
     * @param store Trust policy copied for subsequent HTTPS connections.
     */
    explicit cHttpClient(const cCertStore& store = cCertStore());

    /**
     * @brief Close the kept connections.
     */
    ~cHttpClient();

    /**
     * @brief Close the kept connections now. Call it from the thread which
     *    owns the client, never during a request.
     */
    void closeIdle();

    /**
     * @brief Cancel the active request and wake its socket wait.
     * Cancellation persists. Create a new client for subsequent requests.
     */
    void cancel() { m_operation.cancel(); }

    /**
     * @brief Replace the Cookie request header.
     * @param value Field value without its name, up to 8192 printable ASCII
     *    characters. An empty value removes the header.
     * @throws cException With INVALID_REQUEST for an invalid value. The
     *    previous value is cleared even if validation fails.
     */
    void setCookieHeader(const cString& value);

    /**
     * @brief Replace the Accept-Language request header.
     * @param value Field value without its name, up to 8192 printable ASCII
     *    characters. An empty value removes the header.
     * @throws cException With INVALID_REQUEST for an invalid value. The
     *    previous value is cleared even if validation fails.
     */
    void setAcceptLanguage(const cString& value);

    /**
     * @brief Return the Accept-Language value, so a caller can restore it.
     */
    const cString& getAcceptLanguage() const { return m_acceptLanguage; }

    /**
     * @brief Replace the Origin request header.
     * @param value Field value without its name, as setCookieHeader() takes it.
     * @throws cException With INVALID_REQUEST for an invalid value.
     */
    void setOriginHeader(const cString& value);

    /**
     * @brief Set the Referer field of later requests, empty to send none.
     * @param value Printable ASCII of at most 8192 characters.
     * @throws cException With cNetworkOperation::INVALID_REQUEST.
     */
    void setReferrerHeader(const cString& value);

    /**
     * @brief Replace the caller's own request fields.
     *
     * Accept and Content-Type replace the values the client would write.
     * Every other name must differ from the fields the client controls:
     * Host, User-Agent, Cookie, Accept-Language, Accept-Encoding, Connection,
     * Content-Length, Transfer-Encoding, Origin and Referer.
     *
     * @param headers Fields with a token name and a printable ASCII value,
     *    which may hold tabs. A name occurs once, ignoring case. Content-Type
     *    needs a media type. An empty array removes the fields.
     * @throws cException With INVALID_REQUEST for a forbidden, repeated or
     *    invalid field, or past MAX_HEADERS or MAX_HEADER_BYTES. The previous
     *    fields are cleared even if validation fails.
     */
    void setHeaders(const cArray<cHttpHeader>& headers);

    /**
     * @brief Set the policy over resolved addresses for later requests.
     * @param filter Not owned; it must outlive the requests. NULL allows
     *    every address. A request with no allowed address yields REFUSED.
     */
    void setAddressFilter(cAddressFilter* filter) { m_filter = filter; }

    /**
     * @brief Choose the Accept preference for subsequent requests.
     * @param enabled True to prefer images, false to prefer HTML and text.
     */
    void setImageRequest(bool enabled) { m_imageRequest = enabled; }

    /**
     * @brief Fetch one resource without following redirects.
     *
     * @param secure True to negotiate TLS and verify the server.
     * @param host ASCII host name or unbracketed IP address without a port.
     * @param port Nonzero TCP port in host byte order.
     * @param target ASCII path and optional query starting with a slash.
     *    Encode spaces and non-ASCII bytes and omit the fragment.
     * @param response Overwritten with the response or an error code and
     *    diagnostic. Check response.code before using response.status.
     * @param timeoutMs Total time in milliseconds for resolution, connection,
     *    optional TLS, transfer and decoding. Zero expires immediately.
     * @param maxBytes Maximum body size both before and after content decoding.
     *    The default is 4 MiB. Larger bodies yield TOO_LARGE.
     */
    void get(bool secure, const cString& host, uint16 port, const cString& target,
             cHttpResponse& response, uint32 timeoutMs = 15000, uint32 maxBytes = 4194304);

    /**
     * @brief Submit a URL-encoded form without following redirects.
     *
     * @param secure True to negotiate TLS and verify the server.
     * @param host ASCII host name or unbracketed IP address without a port.
     * @param port Nonzero TCP port in host byte order.
     * @param target ASCII path and optional query starting with a slash.
     * @param body Already encoded application/x-www-form-urlencoded data.
     *    Up to MAX_BODY of printable ASCII without spaces. Empty forms are valid.
     * @param response Overwritten with the response or a transport error.
     * @param timeoutMs Total time for the exchange, including the request body.
     * @param maxBytes Maximum body size both before and after content decoding.
     */
    void post(bool secure, const cString& host, uint16 port, const cString& target,
              const cString& body, cHttpResponse& response, uint32 timeoutMs = 15000,
              uint32 maxBytes = 4194304);

    /**
     * @brief Request the status and headers of one resource.
     *
     * Parameters are those of get(). The response body stays empty, whatever
     * length the headers announce.
     */
    void head(bool secure, const cString& host, uint16 port, const cString& target,
              cHttpResponse& response, uint32 timeoutMs = 15000);

    /**
     * @brief Submit bytes without following redirects.
     *
     * @param body Any bytes up to MAX_BODY, sent unchanged.
     * @param contentType Media type of the body, or empty to send no
     *    Content-Type. A Content-Type field from setHeaders() replaces it.
     * Other parameters are those of post().
     */
    void postData(bool secure, const cString& host, uint16 port, const cString& target,
                  const cBuffer& body, const cString& contentType, cHttpResponse& response,
                  uint32 timeoutMs = 15000, uint32 maxBytes = 4194304);

    /**
     * @brief Send a request of any method without following redirects.
     * @param method A token other than CONNECT and TRACE. HEAD reads no body.
     * @param body Any bytes up to MAX_BODY. Content-Length is sent when the
     *    body is not empty, and always for POST, PUT and PATCH.
     * Other parameters are those of postData().
     */
    void send(const cString& method, bool secure, const cString& host, uint16 port,
              const cString& target, const cBuffer& body, const cString& contentType,
              cHttpResponse& response, uint32 timeoutMs = 15000, uint32 maxBytes = 4194304);

private:
    /// One open connection, in use or kept.
    struct Connection;

    cHttpClient(const cHttpClient&);
    cHttpClient& operator=(const cHttpClient&);

    /// Remove and return a usable kept connection, or an empty pointer.
    cUniquePtr<Connection> takeIdle(bool secure, const cString& host, uint16 port,
                                    bool credentialed);

    /// Keep a connection for a later request, or close it.
    void keepIdle(cUniquePtr<Connection>& connection);

    /// Connect, and negotiate TLS. verdict is set even if the handshake fails.
    cUniquePtr<Connection> open(bool secure, const cString& host, uint16 port,
                                bool credentialed, cCertStore::Verdict& verdict);

    /// Build the request line and fields.
    cString request(const cString& method, bool secure, const cString& host, uint16 port,
                    const cString& target, const cString& contentType, uint32 length) const;

    /// Shared framing, transport, deadline and response handling for all methods.
    void exchange(const cString& method, bool secure, const cString& host, uint16 port,
                  const cString& target, const cBuffer& body, const cString& contentType,
                  cHttpResponse& response, uint32 timeoutMs, uint32 maxBytes);

    cString m_cookieHeader, m_acceptLanguage, m_origin, m_referrer;
    cArray<cHttpHeader> m_headers;
    bool m_imageRequest;
    cAddressFilter* m_filter;
    cCertStore m_store;
    cNetworkOperation m_operation;
    /// Streams in here use m_operation, so they are declared after it.
    cUniquePtr<Connection> m_idle[MAX_IDLE];
};

#endif // XSTL_TLS

/** @} */

#endif // __TBA_STL_STREAM_HTTPCLIENT_H
