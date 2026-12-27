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
 * @file winCertStore.cpp
 * @brief Windows server chain and SSL policy evaluation.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/os/certStore.h"
#include <windows.h>
#include <wincrypt.h>

// The memory store supplies the peer's intermediates for chain building.
// System anchors still determine trust. Apply the SSL policy to the leaf
// with the original server name after building the chain.
cCertStore::Verdict verifyPlatformServer(const cArray<cBuffer>& chain, const cString& host)
{
    HCERTSTORE peers = CertOpenStore(CERT_STORE_PROV_MEMORY, 0, 0, 0, NULL);
    if (!peers) return cCertStore::UNAVAILABLE;
    PCCERT_CONTEXT leaf = NULL;
    bool valid = true;
    for (uint i = 0; valid && i < chain.getSize(); ++i)
        valid = CertAddEncodedCertificateToStore(peers, X509_ASN_ENCODING,
            chain[i].getBuffer(), chain[i].getSize(), CERT_STORE_ADD_ALWAYS, i ? NULL : &leaf) != FALSE;
    cCertStore::Verdict verdict = valid ? cCertStore::UNAVAILABLE : cCertStore::INVALID_CHAIN;
    CERT_CHAIN_PARA params = {};
    params.cbSize = sizeof(params);
    LPSTR usage = (LPSTR)szOID_PKIX_KP_SERVER_AUTH;
    params.RequestedUsage.Usage.cUsageIdentifier = 1;
    params.RequestedUsage.Usage.rgpszUsageIdentifier = &usage;
    PCCERT_CHAIN_CONTEXT built = NULL;
    valid = valid && CertGetCertificateChain(NULL, leaf, NULL, peers, &params,
        CERT_CHAIN_CACHE_ONLY_URL_RETRIEVAL | CERT_CHAIN_DISABLE_AUTH_ROOT_AUTO_UPDATE,
        NULL, &built);
    SSL_EXTRA_CERT_CHAIN_POLICY_PARA ssl = {};
    ssl.cbSize = sizeof(ssl);
    ssl.dwAuthType = AUTHTYPE_SERVER;
    ssl.pwszServerName = (LPWSTR)host.getBuffer();
    CERT_CHAIN_POLICY_PARA policy = {};
    policy.cbSize = sizeof(policy);
    policy.pvExtraPolicyPara = &ssl;
    CERT_CHAIN_POLICY_STATUS status = {};
    status.cbSize = sizeof(status);
    // API failure means the evaluator was unavailable. A successful policy
    // call still reports a rejected chain via dwError.
    if (valid && CertVerifyCertificateChainPolicy(CERT_CHAIN_POLICY_SSL, built, &policy, &status))
    {
        if (status.dwError == 0) verdict = cCertStore::TRUSTED;
        else if (status.dwError == (DWORD)CERT_E_CN_NO_MATCH) verdict = cCertStore::WRONG_HOST;
        else verdict = cCertStore::UNTRUSTED;
    }
    if (built) CertFreeCertificateChain(built);
    if (leaf) CertFreeCertificateContext(leaf);
    CertCloseStore(peers, 0);
    return verdict;
}
