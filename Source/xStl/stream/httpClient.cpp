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
 * @file httpClient.cpp
 * @brief Bounded, single-hop HTTP/1.1 requests.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/stream/httpClient.h"
#include "xStl/stream/inflate.h"
#include "xStl/stream/tlsStream.h"
#include "xStl/os/os.h"
#include "xStl/data/utf16.h"

namespace
{
    typedef cNetworkOperation Net;

    const char* describe(Net::Error code)
    {
        switch (code)
        {
        case Net::CANCELLED: return "Request cancelled";
        case Net::TIMEOUT: return "Request timed out";
        case Net::RESOLUTION: return "Host name resolution failed";
        case Net::CONNECTION: return "Connection failed";
        case Net::TLS_FAILURE: return "TLS connection failed";
        case Net::CERTIFICATE: return "Server certificate verification failed";
        case Net::TRUNCATED: return "Incomplete response";
        case Net::INVALID_REQUEST: return "Invalid HTTP request";
        case Net::INVALID_RESPONSE: return "Invalid HTTP response";
        case Net::TOO_LARGE: return "Response exceeds size limit";
        case Net::ENCODING: return "Unsupported or invalid HTTP encoding";
        case Net::REFUSED: return "Server address refused";
        default: return "Network I/O failed";
        }
    }

    /**
     * @brief Unwrap one HTTP content coding after HTTP message framing.
     *
     * Each gzip member has independent history and checksums. The zlib
     * wrapper describes one stream and its maximum back-reference distance.
     * Both the wire representation and the combined output share the same
     * byte limit. The caller discards partial results on any failure.
     */
    class ContentDecoder
    {
    public:
        ContentDecoder(const cBuffer& input, uint32 limit, Net& operation)
            : m_data(input.getBuffer()), m_size(input.getSize()), m_pos(0),
              m_limit(limit), m_operation(operation) {}

        void decode(cBuffer& output, bool gzip)
        {
            XSTL_TRY
            {
                if (gzip)
                {
                    do
                    {
                        m_operation.remaining();
                        member(output);
                    } while (m_pos < m_size);
                }
                else
                    zlib(output);
            }
            XSTL_CATCH(cException& ex)
            {
                if (ex.getID() == EXCEPTION_FORMAT_ERROR) XSTL_THROW(cException, Net::ENCODING);
                if (ex.getID() == EXCEPTION_OUT_OF_RANGE) XSTL_THROW(cException, Net::TOO_LARGE);
                XSTL_RETHROW;
            }
        }

    private:
        static void check(void* context)
        {
            static_cast<Net*>(context)->remaining();
        }

        // Consume a bounded span before using any field in it.
        const uint8* take(uint32 count)
        {
            if (count > m_size - m_pos) XSTL_THROW(cException, Net::ENCODING);
            const uint8* bytes = m_data + m_pos;
            m_pos += count;
            return bytes;
        }

        uint32 littleEndian(uint count)
        {
            const uint8* bytes = take(count);
            uint32 value = 0;
            for (uint i = 0; i < count; ++i)
                value |= uint32(bytes[i]) << (8 * i);
            return value;
        }

        void skipString()
        {
            while (*take(1))
                if (!(m_pos & 4095)) m_operation.remaining();
        }

        void member(cBuffer& output)
        {
            const uint32 headerStart = m_pos;
            const uint8* header = take(10);
            const uint8 flags = header[3];
            if (header[0] != 0x1f || header[1] != 0x8b || header[2] != 8 || (flags & 0xe0))
                XSTL_THROW(cException, Net::ENCODING);
            if (flags & 4) take(littleEndian(2)); // FEXTRA
            if (flags & 8) skipString();          // FNAME
            if (flags & 16) skipString();         // FCOMMENT
            if (flags & 2)                         // FHCRC
            {
                uint32 crc = cInflate::crc32(header, m_pos - headerStart, check, &m_operation);
                if (littleEndian(2) != (crc & 0xffff)) XSTL_THROW(cException, Net::ENCODING);
            }
            const uint32 start = output.getSize();
            m_pos += cInflate::decode(output, m_data + m_pos, m_size - m_pos,
                                      m_limit, check, &m_operation);
            const uint32 length = output.getSize() - start;
            const uint32 crc = length ? cInflate::crc32(output.getBuffer() + start, length,
                                                         check, &m_operation) : 0;
            if (littleEndian(4) != crc || littleEndian(4) != length)
                XSTL_THROW(cException, Net::ENCODING);
        }

        void zlib(cBuffer& output)
        {
            const uint8* header = take(2);
            const uint32 info = header[0] >> 4;
            if ((header[0] & 15) != 8 || info > 7 || (header[1] & 32) ||
                ((header[0] << 8) + header[1]) % 31)
                XSTL_THROW(cException, Net::ENCODING);
            m_pos += cInflate::decode(output, m_data + m_pos, m_size - m_pos,
                                      m_limit, check, &m_operation, 1U << (info + 8));
            const uint8* trailer = take(4);
            if (m_pos != m_size) XSTL_THROW(cException, Net::ENCODING);
            uint32 low = 1, high = 0;
            for (uint32 i = 0; i < output.getSize(); ++i)
            {
                if (!(i & 4095)) m_operation.remaining();
                low = (low + output[i]) % 65521;
                high = (high + low) % 65521;
            }
            const uint32 expected = (uint32(trailer[0]) << 24) | (uint32(trailer[1]) << 16) |
                                    (uint32(trailer[2]) << 8) | trailer[3];
            if (expected != ((high << 16) | low)) XSTL_THROW(cException, Net::ENCODING);
        }

        const uint8* m_data;
        uint32 m_size, m_pos, m_limit;
        Net& m_operation;
    };

    // RFC 9110 token characters, which field names and media types use.
    bool isTokenChar(character ch)
    {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))
            return true;
        for (const char* other = "!#$%&'*+-.^_`|~"; *other; ++other)
            if (ch == character(*other)) return true;
        return false;
    }

    // type "/" subtype, then optional parameters after a semicolon.
    bool isMediaType(const cString& value)
    {
        uint i = 0;
        while (i < value.length() && isTokenChar(value[i])) ++i;
        if (!i || i == value.length() || value[i] != '/') return false;
        const uint subtype = ++i;
        while (i < value.length() && isTokenChar(value[i])) ++i;
        if (i == subtype) return false;
        while (i < value.length() && (value[i] == ' ' || value[i] == '\t')) ++i;
        return i == value.length() || value[i] == ';';
    }

    // CR, LF, NUL and the other controls would change the request framing.
    bool isFieldValue(const cString& value)
    {
        for (uint i = 0; i < value.length(); ++i)
            if ((value[i] < 32 && value[i] != '\t') || value[i] > 126) return false;
        return true;
    }

    uint32 number(const cString& text, uint base)
    {
        if (!text.length()) XSTL_THROW(cException, Net::INVALID_RESPONSE);
        uint32 result = 0;
        for (uint i = 0; i < text.length(); ++i)
        {
            character ch = text[i];
            uint digit = (ch >= '0' && ch <= '9') ? ch - '0' :
                         (ch >= 'A' && ch <= 'F') ? ch - 'A' + 10 :
                         (ch >= 'a' && ch <= 'f') ? ch - 'a' + 10 : 16;
            if (digit >= base) XSTL_THROW(cException, Net::INVALID_RESPONSE);
            if (result > (0xffffffffU - digit) / base) XSTL_THROW(cException, Net::TOO_LARGE);
            result = result * base + digit;
        }
        return result;
    }

    /**
     * @brief Adapt a nonblocking socket to the reader and writer used by HTTP.
     *
     * The socket's basicIO methods use separate per-call timeouts. Use
     * send() and receive() directly so each wait shares the time budget
     * established before name resolution. The caller owns both objects.
     */
    class Plain
    {
    public:
        Plain(cSocketStream& socket, Net& operation) : m_socket(socket), m_operation(operation) {}
        uint read(void* data, uint length)
        {
            for (;;)
            {
                m_operation.remaining();
                int64 count = m_socket.receive(data, length);
                if (count >= 0) return uint(count);
                m_operation.wait(m_socket, false);
            }
        }
        uint write(const void* data, uint length)
        {
            for (;;)
            {
                m_operation.remaining();
                int64 count = m_socket.send(data, length);
                if (count >= 0) return uint(count);
                m_operation.wait(m_socket, true);
            }
        }
    private:
        cSocketStream& m_socket;
        Net& m_operation;
    };

    /**
     * @brief Parse one HTTP response over either Plain or cTlsStream.
     *
     * The unread range [m_start, m_end) may contain both headers and
     * body bytes. Drain it before reading again. Account for metadata
     * separately from the caller's decoded body limit.
     */
    template<class Stream>
    class Reader
    {
    public:
        Reader(Stream& stream, uint32 limit, Net& operation)
            : m_stream(stream), m_operation(operation), m_limit(limit), m_start(0), m_end(0), m_metadata(0) {}

        // headOnly stops after the headers, as the response to HEAD does.
        void exchange(const cBuffer& message, bool headOnly, cHttpResponse& out)
        {
            uint sent = 0;
            while (sent < message.getSize())
            {
                uint count = m_stream.write(message.getBuffer() + sent, message.getSize() - sent);
                if (!count) XSTL_THROW(cException, Net::IO_ERROR);
                sent += count;
            }
            // Consume informational responses before accepting final
            // headers. A response must have at most one framing method.
            bool chunked = false, sized = false, encoded = false;
            cString coding;
            uint32 size = 0;
            for (;;)
            {
                cString status = line();
                if (status.length() < 12 || (status.left(9) != cString("HTTP/1.1 ") &&
                    status.left(9) != cString("HTTP/1.0 ")) ||
                    (status.length() > 12 && status[12] != ' '))
                    XSTL_THROW(cException, Net::INVALID_RESPONSE);
                out.status = number(status.mid(9, 3), 10);
                if (out.status < 100 || out.status == 101 || out.status > 599)
                    XSTL_THROW(cException, Net::INVALID_RESPONSE);
                for (;;)
                {
                    cString field = line();
                    if (!field.length()) break;
                    if (out.status < 200) continue;
                    uint split = field.find(cString(":"));
                    if (!split || split == field.length()) XSTL_THROW(cException, Net::INVALID_RESPONSE);
                    for (uint i = 0; i < split; ++i)
                        if (field[i] <= 32 || field[i] >= 127) XSTL_THROW(cException, Net::INVALID_RESPONSE);
                    out.headers += field + cString("\r\n");
                    cString key = field.left(split);
                    key.makeLower();
                    cString value = field.mid(split + 1, field.length() - split - 1);
                    value.trim();
                    if (key == cString("content-length"))
                    {
                        if (sized || chunked) XSTL_THROW(cException, Net::INVALID_RESPONSE);
                        sized = true;
                        size = number(value, 10);
                    }
                    else if (key == cString("transfer-encoding"))
                    {
                        if (sized || chunked) XSTL_THROW(cException, Net::INVALID_RESPONSE);
                        if (value.makeLower() != cString("chunked")) XSTL_THROW(cException, Net::ENCODING);
                        chunked = true;
                    }
                    else if (key == cString("content-encoding"))
                    {
                        if (encoded) XSTL_THROW(cException, Net::ENCODING);
                        encoded = true;
                        coding = value.makeLower();
                        if (!headOnly && coding != "identity" && coding != "gzip" &&
                            coding != "deflate")
                            XSTL_THROW(cException, Net::ENCODING);
                    }
                    else if (key == cString("location")) out.location = value;
                    else if (key == cString("content-type")) out.contentType = value;
                }
                if (out.status >= 200) break;
            }
            if (headOnly || out.status == 204 || out.status == 205 || out.status == 304) return;
            // A zero chunk ends the data. Consume the trailer section
            // through its empty line without adding it to response headers.
            cBuffer wire;
            const bool compressed = encoded && coding != "identity";
            cBuffer& body = compressed ? wire : out.body;
            if (chunked)
            {
                for (;;)
                {
                    cString chunk = line();
                    size = number(chunk.left(chunk.find(cString(";"))), 16);
                    if (!size) break;
                    copy(body, size);
                    if (line().length()) XSTL_THROW(cException, Net::INVALID_RESPONSE);
                }
                while (line().length()) {}
            }
            else if (sized) copy(body, size);
            else while (fill()) copy(body, m_end - m_start);
            if (compressed)
                ContentDecoder(wire, m_limit, m_operation).decode(out.body, coding == "gzip");
        }

    private:
        bool fill()
        {
            if (m_start < m_end) return true;
            m_start = 0;
            m_end = m_stream.read(m_buffer, sizeof(m_buffer));
            return m_end != 0;
        }

        cString line()
        {
            cString text;
            for (;;)
            {
                if (!fill()) XSTL_THROW(cException, Net::TRUNCATED);
                uint8 ch = m_buffer[m_start++];
                if (++m_metadata > 65536 || text.length() > 16384)
                    XSTL_THROW(cException, Net::TOO_LARGE);
                if (ch == 13)
                {
                    if (!fill() || m_buffer[m_start++] != 10) XSTL_THROW(cException, Net::INVALID_RESPONSE);
                    return text;
                }
                if ((ch < 32 && ch != 9) || ch == 127) XSTL_THROW(cException, Net::INVALID_RESPONSE);
                text += character(ch);
            }
        }

        void copy(cBuffer& body, uint32 size)
        {
            uint offset = body.getSize();
            if (size > m_limit - offset) XSTL_THROW(cException, Net::TOO_LARGE);
            while (size)
            {
                if (!fill()) XSTL_THROW(cException, Net::TRUNCATED);
                uint count = size < m_end - m_start ? size : m_end - m_start;
                body.changeSize(offset + count);
                cOS::memcpy(body.getBuffer() + offset, m_buffer + m_start, count);
                offset += count;
                m_start += count;
                size -= count;
            }
        }

        Stream& m_stream;
        Net& m_operation;
        uint32 m_limit, m_start, m_end, m_metadata;
        uint8 m_buffer[16384];
    };
}

// Header values are strictly printable ASCII, preventing CR/LF and other
// control characters from changing the request framing.
static void setHeaderValue(cString& destination, const cString& value)
{
    destination = cString();
    if (value.length() > 8192) XSTL_THROW(cException, cNetworkOperation::INVALID_REQUEST);
    for (uint i = 0; i < value.length(); ++i)
        if (value[i] < 32 || value[i] > 126)
            XSTL_THROW(cException, cNetworkOperation::INVALID_REQUEST);
    destination = value;
}

void cHttpClient::setCookieHeader(const cString& value) { setHeaderValue(m_cookieHeader, value); }
void cHttpClient::setAcceptLanguage(const cString& value) { setHeaderValue(m_acceptLanguage, value); }
void cHttpClient::setOriginHeader(const cString& value) { setHeaderValue(m_origin, value); }
void cHttpClient::setReferrerHeader(const cString& value) { setHeaderValue(m_referrer, value); }

void cHttpClient::setHeaders(const cArray<cHttpHeader>& headers)
{
    static const char* const owned[] = {
        "host", "user-agent", "cookie", "accept-language", "accept-encoding", "connection",
        "content-length", "transfer-encoding", "origin", "referer"};
    m_headers.changeSize(0);
    if (headers.getSize() > MAX_HEADERS) XSTL_THROW(cException, Net::INVALID_REQUEST);
    cArray<cString> names(headers.getSize());
    uint32 total = 0;
    for (uint i = 0; i < headers.getSize(); ++i)
    {
        const cHttpHeader& header = headers[i];
        const uint32 nameSize = header.name.length(), valueSize = header.value.length();
        if (!nameSize || nameSize > MAX_HEADER_BYTES - total ||
            valueSize > MAX_HEADER_BYTES - total - nameSize || !isFieldValue(header.value))
            XSTL_THROW(cException, Net::INVALID_REQUEST);
        total += nameSize + valueSize;
        for (uint j = 0; j < nameSize; ++j)
            if (!isTokenChar(header.name[j])) XSTL_THROW(cException, Net::INVALID_REQUEST);
        names[i] = header.name;
        names[i].makeLower();
        for (uint j = 0; j < sizeof(owned) / sizeof(owned[0]); ++j)
            if (names[i] == cString(owned[j])) XSTL_THROW(cException, Net::INVALID_REQUEST);
        for (uint j = 0; j < i; ++j)
            if (names[i] == names[j]) XSTL_THROW(cException, Net::INVALID_REQUEST);
        if (names[i] == cString("content-type") && !isMediaType(header.value))
            XSTL_THROW(cException, Net::INVALID_REQUEST);
    }
    m_headers = headers;
}

// Validate the authority and origin-form target before constructing the
// request line. IPv6 literals need brackets only in the Host field.
cString cHttpClient::request(const cString& method, bool secure, const cString& host, uint16 port,
                             const cString& target, const cString& contentType,
                             uint32 length) const
{
    if (!host.length() || host.length() > 253 || !port || !target.length() ||
        target.length() > 65536 || target[0] != '/')
        XSTL_THROW(cException, Net::INVALID_REQUEST);
    bool ipv6 = false;
    for (uint i = 0; i < host.length(); ++i)
    {
        character ch = host[i];
        if (ch == ':') ipv6 = true;
        else if (!(ch == '.' || ch == '-' || (ch >= 'a' && ch <= 'z') ||
                   (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')))
            XSTL_THROW(cException, Net::INVALID_REQUEST);
    }
    for (uint i = 0; i < target.length(); ++i)
        if (target[i] <= 32 || target[i] > 126 || target[i] == '#' || target[i] == '\\')
            XSTL_THROW(cException, Net::INVALID_REQUEST);
    cString authority = ipv6 ? cString("[") + host + cString("]") : host;
    if (port != (secure ? 443 : 80)) authority += cString(":") + cString(uint32(port));

    // The caller's Accept and Content-Type take the place of the defaults.
    cString accept = m_imageRequest ? cString("image/*,*/*;q=0.8") :
                                      cString("text/html,text/plain,*/*;q=0.5");
    cString type = contentType, others;
    for (uint i = 0; i < m_headers.getSize(); ++i)
    {
        cString name = m_headers[i].name;
        name.makeLower();
        if (name == cString("accept")) accept = m_headers[i].value;
        else if (name == cString("content-type")) type = m_headers[i].value;
        else others += cString("\r\n") + m_headers[i].name + cString(": ") + m_headers[i].value;
    }

    // These carry a length even when it is zero.
    const bool framed = length || method == cString("POST") || method == cString("PUT") ||
                        method == cString("PATCH");
    cString result = method + cString(" ") +
        target + cString(" HTTP/1.1\r\nHost: ") + authority +
        cString("\r\nUser-Agent: Chevron/1.0\r\nAccept: ") + accept;
    if (m_cookieHeader.length()) result += cString("\r\nCookie: ") + m_cookieHeader;
    if (m_acceptLanguage.length()) result += cString("\r\nAccept-Language: ") + m_acceptLanguage;
    if (m_origin.length()) result += cString("\r\nOrigin: ") + m_origin;
    if (m_referrer.length()) result += cString("\r\nReferer: ") + m_referrer;
    result += others;
    if (type.length()) result += cString("\r\nContent-Type: ") + type;
    if (framed) result += cString("\r\nContent-Length: ") + cString(length);
    result += cString("\r\nAccept-Encoding: gzip, deflate\r\nConnection: close\r\n\r\n");
    return result;
}

void cHttpClient::get(bool secure, const cString& host, uint16 port, const cString& target,
                      cHttpResponse& response, uint32 timeoutMs, uint32 maxBytes)
{
    exchange(cString("GET"), secure, host, port, target, cBuffer(), cString(), response, timeoutMs,
             maxBytes);
}

void cHttpClient::head(bool secure, const cString& host, uint16 port, const cString& target,
                       cHttpResponse& response, uint32 timeoutMs)
{
    exchange(cString("HEAD"), secure, host, port, target, cBuffer(), cString(), response, timeoutMs, 0);
}

void cHttpClient::post(bool secure, const cString& host, uint16 port, const cString& target,
                       const cString& body, cHttpResponse& response, uint32 timeoutMs, uint32 maxBytes)
{
    response = cHttpResponse();
    bool encoded = body.length() <= MAX_BODY;
    for (uint i = 0; encoded && i < body.length(); ++i)
        encoded = body[i] > 32 && body[i] <= 126;
    if (!encoded)
    {
        response.code = Net::INVALID_REQUEST;
        response.error = cString(describe(response.code));
        return;
    }
    cBuffer bytes(body.length());
    for (uint i = 0; i < body.length(); ++i)
        bytes[i] = uint8(body[i]);
    exchange(cString("POST"), secure, host, port, target, bytes,
             cString("application/x-www-form-urlencoded"), response, timeoutMs, maxBytes);
}

void cHttpClient::postData(bool secure, const cString& host, uint16 port, const cString& target,
                           const cBuffer& body, const cString& contentType,
                           cHttpResponse& response, uint32 timeoutMs, uint32 maxBytes)
{
    response = cHttpResponse();
    if (body.getSize() > MAX_BODY || contentType.length() > 8192 || !isFieldValue(contentType) ||
        (contentType.length() && !isMediaType(contentType)))
    {
        response.code = Net::INVALID_REQUEST;
        response.error = cString(describe(response.code));
        return;
    }
    exchange(cString("POST"), secure, host, port, target, body, contentType, response, timeoutMs,
             maxBytes);
}

void cHttpClient::send(const cString& method, bool secure, const cString& host, uint16 port,
                       const cString& target, const cBuffer& body, const cString& contentType,
                       cHttpResponse& response, uint32 timeoutMs, uint32 maxBytes)
{
    response = cHttpResponse();
    cString name = method;
    name.makeLower();
    bool valid = method.length() && method.length() <= 32 && name != cString("connect") &&
                 name != cString("trace") && name != cString("track");
    for (uint i = 0; valid && i < method.length(); ++i) valid = isTokenChar(method[i]);
    if (!valid || body.getSize() > MAX_BODY || contentType.length() > 8192 ||
        !isFieldValue(contentType) || (contentType.length() && !isMediaType(contentType)))
    {
        response.code = Net::INVALID_REQUEST;
        response.error = cString(describe(response.code));
        return;
    }
    exchange(method, secure, host, port, target, body, contentType, response, timeoutMs,
             maxBytes);
}

void cHttpClient::exchange(const cString& method, bool secure, const cString& host, uint16 port,
                           const cString& target, const cBuffer& body, const cString& contentType,
                           cHttpResponse& response, uint32 timeoutMs, uint32 maxBytes)
{
    response = cHttpResponse();
    cCertStore::Verdict verdict = cCertStore::NOT_CHECKED;
    m_operation.begin(timeoutMs);
    XSTL_TRY
    {
        const cNString fields = cUtf16::toUtf8(request(method, secure, host, port, target,
                                                       contentType, body.getSize()));
        cBuffer message(fields.length() + body.getSize());
        cOS::memcpy(message.getBuffer(), fields.getBuffer(), fields.length());
        if (body.getSize())
            cOS::memcpy(message.getBuffer() + fields.length(), body.getBuffer(), body.getSize());
        cUniquePtr<cSocketStream> socket = m_operation.connect(host, port, m_filter);
        if (secure)
        {
            cTlsStream tls(static_cast<cUniquePtr<cSocketStream>&&>(socket), m_operation);
            XSTL_TRY { tls.handshake(host, m_store, true); }
            XSTL_CATCH_ALL { verdict = tls.certificateVerdict(); XSTL_RETHROW; }
            verdict = tls.certificateVerdict();
            Reader<basicIO>(tls, maxBytes, m_operation)
                .exchange(message, method == cString("HEAD"), response);
        }
        else
        {
            Plain plain(*socket, m_operation);
            Reader<Plain>(plain, maxBytes, m_operation)
                .exchange(message, method == cString("HEAD"), response);
        }
        m_operation.remaining();
        response.certificateVerdict = verdict;
    }
    XSTL_CATCH(cException& ex)
    {
        // Drop partial data on failure, retaining a completed trust
        // decision even if a later read or framing check failed.
        response = cHttpResponse();
        response.certificateVerdict = verdict;
        uint32 code = ex.getID();
        response.code = code >= Net::CANCELLED && code <= Net::REFUSED ? Net::Error(code) : Net::IO_ERROR;
        response.error = cString(describe(response.code));
    }
}
