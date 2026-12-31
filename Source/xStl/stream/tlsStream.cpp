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
 * @file tlsStream.cpp
 * @brief Verified client TLS over a nonblocking socket.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/stream/tlsStream.h"
#include "xStl/data/utf16.h"
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>

namespace
{
    // BIO callbacks may not propagate C++ exceptions through the provider.
    int receiveBytes(BIO* bio, char* out, int length)
    {
        BIO_clear_retry_flags(bio);
        XSTL_TRY
        {
            int count = int(static_cast<cSocketStream*>(BIO_get_data(bio))->receive(out, length));
            if (count == cSocketStream::IO_WOULD_BLOCK) BIO_set_retry_read(bio);
            if (!count && length > 0) BIO_set_shutdown(bio, 1);
            return count;
        }
        XSTL_CATCH_ALL { return -1; }
    }

    int sendBytes(BIO* bio, const char* in, int length)
    {
        BIO_clear_retry_flags(bio);
        XSTL_TRY
        {
            int count = int(static_cast<cSocketStream*>(BIO_get_data(bio))->send(in, length));
            if (count == cSocketStream::IO_WOULD_BLOCK) BIO_set_retry_write(bio);
            return count;
        }
        XSTL_CATCH_ALL { return -1; }
    }

    // The receive callback records transport EOF in the BIO shutdown
    // flag. OpenSSL can then distinguish a short read from a retry.
    long control(BIO* bio, int command, long, void*)
    {
        if (command == BIO_CTRL_EOF) return BIO_get_shutdown(bio);
        return command == BIO_CTRL_FLUSH ? 1 : 0;
    }

    void appendCertificate(cArray<cBuffer>& chain, X509* cert)
    {
        int size = i2d_X509(cert, NULL);
        if (size <= 0) XSTL_THROW(cException, cNetworkOperation::CERTIFICATE);
        cBuffer bytes(size);
        unsigned char* out = bytes.getBuffer();
        if (i2d_X509(cert, &out) != size) XSTL_THROW(cException, cNetworkOperation::CERTIFICATE);
        chain.append(bytes);
    }
}

/**
 * @brief Own the socket and OpenSSL objects for a single handshake.
 *
 * SSL owns the attached BIO, which borrows the socket and its method.
 * Destroy SSL before the BIO method. The operation is borrowed from
 * the caller and supplies the deadline for all retries.
 */
struct cTlsStream::State
{
    cUniquePtr<cSocketStream> socket;
    cNetworkOperation& operation;
    cString host;
    cCertStore store;
    BIO_METHOD* method;
    SSL_CTX* context;
    SSL* ssl;
    cCertStore::Verdict verdict;
    bool active, eos;

    State(cSocketStream* connected, cNetworkOperation& op)
        : socket(connected), operation(op), method(NULL), context(NULL), ssl(NULL),
          verdict(cCertStore::NOT_CHECKED), active(false), eos(false) {}

    ~State()
    {
        // Only one nonblocking attempt to transmit close_notify.
        if (active) SSL_shutdown(ssl);
        SSL_free(ssl);
        SSL_CTX_free(context);
        BIO_meth_free(method);
    }

    // Pass a leaf-first DER chain to the platform-independent store.
    // Save the verdict before returning to OpenSSL so callers can inspect
    // a rejected handshake even when SSL_connect fails.
    static int verifyCallback(X509_STORE_CTX* ctx, void* arg)
    {
        State& state = *static_cast<State*>(arg);
        state.verdict = cCertStore::UNAVAILABLE;
        XSTL_TRY
        {
            cArray<cBuffer> chain;
            X509* leaf = X509_STORE_CTX_get0_cert(ctx);
            appendCertificate(chain, leaf);
            STACK_OF(X509)* peers = X509_STORE_CTX_get0_untrusted(ctx);
            for (int i = 0; i < sk_X509_num(peers); ++i)
            {
                X509* peer = sk_X509_value(peers, i);
                if (peer != leaf) appendCertificate(chain, peer);
            }
            state.verdict = state.store.verify(chain, state.host);
        }
        XSTL_CATCH_ALL {}
        X509_STORE_CTX_set_error(ctx, state.verdict == cCertStore::TRUSTED ? X509_V_OK : X509_V_ERR_CERT_REJECTED);
        return state.verdict == cCertStore::TRUSTED ? 1 : 0;
    }

    // Classify the last SSL call before any other OpenSSL operation.
    // Either read or write may require readiness in the other direction.
    void retry(int result, bool reading)
    {
        int error = SSL_get_error(ssl, result);
        if (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE)
        {
            operation.wait(*socket, error == SSL_ERROR_WANT_WRITE);
            return;
        }
        active = false;
        if (reading && error == SSL_ERROR_ZERO_RETURN)
        {
            eos = true;
            return;
        }
        if (SSL_get_verify_result(ssl) != X509_V_OK)
            XSTL_THROW(cException, cNetworkOperation::CERTIFICATE);
        if ((reading && BIO_eof(SSL_get_rbio(ssl))) ||
            ERR_GET_REASON(ERR_peek_last_error()) == SSL_R_UNEXPECTED_EOF_WHILE_READING)
            XSTL_THROW(cException, cNetworkOperation::TRUNCATED);
        XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    }
};

cTlsStream::cTlsStream(cUniquePtr<cSocketStream> socket, cNetworkOperation& operation)
    : m_state(new State(socket.release(), operation))
{
    initSeek();
    if (!m_state->socket.getPointer()) XSTL_THROW(cException, cNetworkOperation::CONNECTION);
    m_state->socket->setNonBlocking(true);
}

cTlsStream::~cTlsStream() {}
void cTlsStream::close() { m_state.reset(); }
cCertStore::Verdict cTlsStream::certificateVerdict() const
{
    return m_state.getPointer() ? m_state->verdict : cCertStore::NOT_CHECKED;
}

void cTlsStream::handshake(const cString& host, const cCertStore& trust, bool http11)
{
    if (!m_state.getPointer() || m_state->context || !host.length())
        XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    State& state = *m_state;
    state.operation.remaining();
    state.host = host;
    state.store = trust;
    state.context = SSL_CTX_new(TLS_client_method());
    if (!state.context || !SSL_CTX_set_min_proto_version(state.context, TLS1_2_VERSION))
        XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    SSL_CTX_set_options(state.context, SSL_OP_NO_RENEGOTIATION | SSL_OP_NO_TICKET);
    SSL_CTX_set_session_cache_mode(state.context, SSL_SESS_CACHE_OFF);
    SSL_CTX_set_verify(state.context, SSL_VERIFY_PEER, NULL);
    SSL_CTX_set_cert_verify_callback(state.context, State::verifyCallback, &state);
    state.ssl = SSL_new(state.context);
    // OpenSSL assigns a finite, process-wide index to each distinct BIO type.
    static const int socketType = BIO_get_new_index();
    if (socketType < BIO_TYPE_START) XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    state.method = BIO_meth_new(BIO_TYPE_SOURCE_SINK | socketType, "xStl socket");
    if (!state.ssl || !state.method ||
        !BIO_meth_set_read(state.method, receiveBytes) ||
        !BIO_meth_set_write(state.method, sendBytes) ||
        !BIO_meth_set_ctrl(state.method, control))
        XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    BIO* bio = BIO_new(state.method);
    if (!bio) XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    BIO_set_data(bio, state.socket.getPointer());
    BIO_set_init(bio, 1);
    BIO_set_shutdown(bio, 0);
    SSL_set_bio(state.ssl, bio, bio);
    // IP literals still undergo certificate verification, but only DNS
    // names are sent in the server name extension.
    const cNString name = cUtf16::toUtf8(host);
    ASN1_OCTET_STRING* ip = a2i_IPADDRESS(name.getBuffer());
    if (ip) ASN1_OCTET_STRING_free(ip);
    else if (!SSL_set_tlsext_host_name(state.ssl, name.getBuffer()))
        XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    const unsigned char protocol[] = {8, 'h','t','t','p','/','1','.','1'};
    if (http11 && SSL_set_alpn_protos(state.ssl, protocol, sizeof(protocol)) != 0)
        XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    for (;;)
    {
        state.operation.remaining();
        ERR_clear_error();
        int result = SSL_connect(state.ssl);
        if (result == 1) break;
        state.retry(result, false);
    }
    state.operation.remaining();
    if (state.verdict != cCertStore::TRUSTED) XSTL_THROW(cException, cNetworkOperation::CERTIFICATE);
    state.active = true;
}

uint cTlsStream::read(void* buffer, uint size)
{
    if (!size || isEOS()) return 0;
    if (!m_state->active) XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    while (!isEOS())
    {
        m_state->operation.remaining();
        ERR_clear_error();
        int result = SSL_read(m_state->ssl, buffer, size > 16384 ? 16384 : size);
        if (result > 0) return result;
        m_state->retry(result, true);
    }
    return 0;
}

uint cTlsStream::write(const void* buffer, uint size)
{
    if (!size) return 0;
    if (!m_state.getPointer() || !m_state->active) XSTL_THROW(cException, cNetworkOperation::TLS_FAILURE);
    for (;;)
    {
        m_state->operation.remaining();
        ERR_clear_error();
        int result = SSL_write(m_state->ssl, buffer, size > 16384 ? 16384 : size);
        if (result > 0) return result;
        m_state->retry(result, false);
    }
}

bool cTlsStream::isIdle()
{
    if (!m_state.getPointer() || !m_state->active || m_state->eos || SSL_has_pending(m_state->ssl))
        return false;
    // One nonblocking look. It consumes records which carry no data, such as
    // a late session ticket, and finds a closed or a broken connection.
    ERR_clear_error();
    uint8 byte;
    const int result = SSL_peek(m_state->ssl, &byte, 1);
    if (result > 0) return false;
    const int error = SSL_get_error(m_state->ssl, result);
    ERR_clear_error();
    // close_notify may not follow a fatal error.
    if (error == SSL_ERROR_SYSCALL || error == SSL_ERROR_SSL) m_state->active = false;
    return error == SSL_ERROR_WANT_READ;
}

bool cTlsStream::isEOS() { return !m_state.getPointer() || m_state->eos; }
uint cTlsStream::getPointer() const { XSTL_THROW(cException, EXCEPTION_SEEK_ERROR); }
uint cTlsStream::length() const { XSTL_THROW(cException, EXCEPTION_SEEK_ERROR); }

void cTlsStream::initSeek()
{
    canSeekForward = true;
    canLength = canSeekFromBegin = canSeekBackward = canSeekFromEnd = canGetPointer = false;
}

void cTlsStream::seek(int distance, basicInput::seekMethod method)
{
    if (distance < 0 || method != IO_SEEK_CUR) XSTL_THROW(cException, EXCEPTION_SEEK_ERROR);
    uint8 discard[1024];
    while (distance)
    {
        uint count = read(discard, distance > 1024 ? 1024 : distance);
        if (!count) XSTL_THROW(cException, EXCEPTION_SEEK_ERROR);
        distance -= count;
    }
}
