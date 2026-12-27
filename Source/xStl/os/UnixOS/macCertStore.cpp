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
 * @file macCertStore.cpp
 * @brief macOS server trust evaluation.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/os/certStore.h"
#include <Security/Security.h>
#include "xStl/data/utf16.h"

// Keep certificates in peer order for SecTrust. The SSL policy checks
// the requested host as part of evaluation. Disable network fetching
// so verification uses the supplied chain and locally available data.
cCertStore::Verdict verifyPlatformServer(const cArray<cBuffer>& chain, const cString& host)
{
    CFMutableArrayRef peers = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    if (!peers) return cCertStore::UNAVAILABLE;
    for (uint i = 0; i < chain.getSize(); ++i)
    {
        CFDataRef der = CFDataCreate(NULL, chain[i].getBuffer(), chain[i].getSize());
        SecCertificateRef cert = der ? SecCertificateCreateWithData(NULL, der) : NULL;
        if (der) CFRelease(der);
        if (!cert)
        {
            CFRelease(peers);
            return cCertStore::INVALID_CHAIN;
        }
        CFArrayAppendValue(peers, cert);
        CFRelease(cert);
    }
    const cNString hostUtf8 = cUtf16::toUtf8(host);
    CFStringRef name = CFStringCreateWithCString(NULL, hostUtf8.getBuffer(),
                                               kCFStringEncodingUTF8);
    SecPolicyRef policy = name ? SecPolicyCreateSSL(true, name) : NULL;
    SecTrustRef trust = NULL;
    CFErrorRef error = NULL;
    bool available = policy && SecTrustCreateWithCertificates(peers, policy, &trust) == errSecSuccess &&
                 SecTrustSetNetworkFetchAllowed(trust, false) == errSecSuccess;
    bool valid = available && SecTrustEvaluateWithError(trust, &error);
    bool wrongHost = error && CFErrorGetCode(error) == errSecHostNameMismatch;
    if (error) CFRelease(error);
    if (trust) CFRelease(trust);
    if (policy) CFRelease(policy);
    if (name) CFRelease(name);
    CFRelease(peers);
    if (!available) return cCertStore::UNAVAILABLE;
    return valid ? cCertStore::TRUSTED : (wrongHost ? cCertStore::WRONG_HOST : cCertStore::UNTRUSTED);
}
