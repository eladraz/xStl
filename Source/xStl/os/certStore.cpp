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
 * @file certStore.cpp
 * @brief TLS server chain and identity verification.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/os/certStore.h"
#include <openssl/x509v3.h>
#include "xStl/os/mutex.h"
#include "xStl/os/lock.h"
#include "xStl/os/os.h"
#include "xStl/data/utf16.h"

#if defined(__APPLE__) || defined(XSTL_WINDOWS)
cCertStore::Verdict verifyPlatformServer(const cArray<cBuffer>&, const cString&);
#endif

namespace
{
/// Per-verification OpenSSL objects. The context borrows the chain and
/// trust store, so it must be released first, including on early returns.
struct Chain
{
    X509_STORE* roots;
    X509_STORE_CTX* context;
    STACK_OF(X509) * peers;
    Chain() : roots(NULL), context(X509_STORE_CTX_new()), peers(sk_X509_new_null())
    {
    }
    ~Chain()
    {
        X509_STORE_CTX_free(context);
        X509_STORE_free(roots);
        sk_X509_pop_free(peers, X509_free);
    }
};
} // namespace

/**
 * @brief Root store shared by copies of one trust configuration.
 *
 * The mutex protects replacement of the roots and the load timestamp.
 * Each check takes its own reference so refresh() can invalidate the
 * cache while earlier checks finish against their original roots.
 */
struct cCertStore::Cache
{
    cMutex mutex;
    X509_STORE* roots;
    uint64 loaded;
    Cache() : roots(NULL), loaded(0)
    {
    }
    ~Cache()
    {
        X509_STORE_free(roots);
    }
};

cSmartPtr<cCertStore::Cache> cCertStore::systemCache()
{
    static cSmartPtr<Cache> shared(new Cache());
    return shared;
}
cCertStore::cCertStore() : m_cache(systemCache()), m_system(true)
{
}
cCertStore::cCertStore(const cString& file) : m_cache(new Cache()), m_system(false), m_file(file)
{
}
cCertStore::cCertStore(const cCertStore& other)
    : m_cache(other.m_cache), m_system(other.m_system), m_file(other.m_file)
{
}
cCertStore& cCertStore::operator=(const cCertStore& other)
{
    if (this != &other)
    {
        m_cache = other.m_cache;
        m_system = other.m_system;
        m_file = other.m_file;
    }
    return *this;
}
cCertStore::~cCertStore()
{
}
void cCertStore::refresh()
{
    cLock lock(m_cache->mutex);
    X509_STORE_free(m_cache->roots);
    m_cache->roots = NULL;
}

cCertStore::Verdict cCertStore::verify(const cArray<cBuffer>& chain, const cString& host) const
{
    if (!chain.getSize() || !host.length())
        return INVALID_CHAIN;
    for (uint i = 0; i < host.length(); ++i)
        if (host[i] <= 32 || host[i] > 126)
            return WRONG_HOST;
#if defined(__APPLE__) || defined(XSTL_WINDOWS)
    if (m_system)
        return verifyPlatformServer(chain, host);
#endif
    Chain parsed;
    if (!parsed.context || !parsed.peers)
        return UNAVAILABLE;
    {
        cLock lock(m_cache->mutex);
        const uint64 now = cOS::getTickMilliseconds();
        if (m_cache->roots && (now < m_cache->loaded || now - m_cache->loaded >= 300000))
        {
            X509_STORE_free(m_cache->roots);
            m_cache->roots = NULL;
        }
        if (!m_cache->roots)
        {
            X509_STORE* roots = X509_STORE_new();
            if (!roots)
                return UNAVAILABLE;
            const cNString fileUtf8 = cUtf16::toUtf8(m_file);
            if (m_system ? !X509_STORE_set_default_paths(roots)
                         : !X509_STORE_load_file(roots, fileUtf8.getBuffer()))
            {
                X509_STORE_free(roots);
                return UNAVAILABLE;
            }
            m_cache->roots = roots;
            m_cache->loaded = now;
        }
        if (!X509_STORE_up_ref(m_cache->roots))
            return UNAVAILABLE;
        parsed.roots = m_cache->roots;
    }
    // Parsing is outside the cache lock. Each input buffer must contain
    // exactly one DER certificate, with no trailing bytes.
    for (uint i = 0; i < chain.getSize(); ++i)
    {
        const unsigned char* bytes = chain[i].getBuffer();
        X509* cert = d2i_X509(NULL, &bytes, chain[i].getSize());
        if (!cert || bytes != chain[i].getBuffer() + chain[i].getSize() ||
            !sk_X509_push(parsed.peers, cert))
        {
            X509_free(cert);
            return INVALID_CHAIN;
        }
    }
    X509* leaf = sk_X509_value(parsed.peers, 0);
    if (!X509_STORE_CTX_init(parsed.context, parsed.roots, leaf, parsed.peers) ||
        !X509_STORE_CTX_set_purpose(parsed.context, X509_PURPOSE_SSL_SERVER))
        return UNAVAILABLE;
    X509_VERIFY_PARAM* params = X509_STORE_CTX_get0_param(parsed.context);
    const cNString name = cUtf16::toUtf8(host);
    X509_VERIFY_PARAM_set_hostflags(params, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
    // A numeric address must match an IP address identity. Use the DNS
    // matching rules only when the input does not parse as an address.
    if (!X509_VERIFY_PARAM_set1_ip_asc(params, name.getBuffer()) &&
        !X509_VERIFY_PARAM_set1_host(params, name.getBuffer(), 0))
        return WRONG_HOST;
    if (X509_verify_cert(parsed.context) == 1)
        return TRUSTED;
    int error = X509_STORE_CTX_get_error(parsed.context);
    return error == X509_V_ERR_HOSTNAME_MISMATCH || error == X509_V_ERR_IP_ADDRESS_MISMATCH
               ? WRONG_HOST
               : UNTRUSTED;
}
