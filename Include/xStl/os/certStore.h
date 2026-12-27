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

#ifndef __TBA_STL_OS_CERTSTORE_H
#define __TBA_STL_OS_CERTSTORE_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file certStore.h
 * @brief Server certificate verification for the optional TLS client.
 *
 * @details Enable XSTL_TLS to use the store. The default policy uses
 *    native trust on Windows and macOS and OpenSSL default paths on Linux.
 *    A PEM file replaces the system anchors for that store.
 *
 * @author Elad Raz
 */

#if defined(XSTL_TLS) && XSTL_TLS

#include "xStl/stream/basicIO.h"
#include "xStl/data/smartptr.h"

/**
 * @brief Verify a server certificate chain and the requested host identity.
 *
 * OpenSSL root stores are loaded on demand and cached for five minutes.
 * Copies share this cache. Native system verification evaluates each
 * chain separately with network fetching disabled.
 */
class cCertStore
{
public:
    /**
     * @brief Result of the server identity and trust checks.
     */
    enum Verdict
    {
        TRUSTED, ///< The chain and requested identity passed verification.
        INVALID_CHAIN, ///< The chain is missing or a certificate could not be decoded.
        UNTRUSTED, ///< The trust policy rejected the chain.
        WRONG_HOST, ///< The host is invalid or does not match the certificate.
        UNAVAILABLE, ///< The trust store or verification service could not be used.
        NOT_CHECKED ///< No certificate verdict is available yet.
    };

    /**
     * @brief Use the system trust policy and its shared cache.
     */
    cCertStore();

    /**
     * @brief Use a private set of trust anchors.
     * @param pemFile Path to a PEM bundle, loaded on the first verification.
     *    A load failure yields UNAVAILABLE.
     */
    explicit cCertStore(const cString& pemFile);

    /**
     * @brief Share another store's trust configuration and cache.
     * @param other Store to copy.
     */
    cCertStore(const cCertStore& other);

    /**
     * @brief Adopt another store's trust configuration and cache.
     * @param other Store to copy.
     * @return A reference to this store.
     */
    cCertStore& operator=(const cCertStore& other);

    /**
     * @brief Release this reference to the shared trust data.
     */
    ~cCertStore();

    /**
     * @brief Invalidate the cached roots for this store and its copies.
     *
     * The next OpenSSL verification reloads the roots. In-progress checks
     * retain their current roots. Native system checks already run afresh.
     */
    void refresh();

    /**
     * @brief Check a server's certificate chain against the requested identity.
     *
     * @param chain DER certificates, one per buffer. Supply the leaf first,
     *    followed by any intermediates provided by the peer.
     * @param host Printable ASCII DNS name or unbracketed IP address without
     *    a port. Supply the original server name when connecting through DNS.
     * @return TRUSTED on success or a verdict describing the failure.
     */
    Verdict verify(const cArray<cBuffer>& chain, const cString& host) const;

private:
    struct Cache;
    static cSmartPtr<Cache> systemCache();
    mutable cSmartPtr<Cache> m_cache;
    bool m_system;
    cString m_file;
};

#endif // XSTL_TLS

/** @} */

#endif // __TBA_STL_OS_CERTSTORE_H
