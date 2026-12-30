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
 * @file test_httpClient.cpp
 * @brief Transport checks for the loopback fixture.
 * @author Elad Raz
 */

#include "xStl/stream/httpClient.h"
#include "xStl/os/thread.h"
#include "xStl/os/os.h"
#include "xStl/stream/fileStream.h"

static void* cancelLater(void* context)
{
    cOS::sleepMillisecond(80);
    static_cast<cHttpClient*>(context)->cancel();
    return NULL;
}

static bool copyFile(const char* from, const char* to)
{
    XSTL_TRY
    {
        cFileStream input(cString(from), cFile::READ);
        cFileStream output(cString(to), cFile::WRITE | cFile::CREATE);
        uint size = input.length();
        cBuffer bytes(size);
        if (input.read(bytes.getBuffer(), size) != size)
            return false;
        return output.write(bytes.getBuffer(), size) == size;
    }
    XSTL_CATCH_ALL
    {
        return false;
    }
}
static int cacheTest(char** argv)
{
    cFileStream input(cString(argv[9]), cFile::READ);
    uint size = input.length();
    if (!size || size > 16384)
        return 21;
    cBuffer der(size);
    if (input.read(der.getBuffer(), size) != size)
        return 21;
    cArray<cBuffer> chain;
    chain.append(der);
    cOS::setVirtualTimeMilliseconds(1000);
    cCertStore store{cString(argv[6])};
    cCertStore copy(store);
    if (store.verify(chain, "localhost") != cCertStore::TRUSTED)
        return 22;
    if (!copyFile(argv[8], argv[6]))
        return 23;
    if (copy.verify(chain, "localhost") != cCertStore::TRUSTED)
        return 24;
    cOS::advanceVirtualTimeMilliseconds(299999);
    if (store.verify(chain, "localhost") != cCertStore::TRUSTED)
        return 25;
    cOS::advanceVirtualTimeMilliseconds(1);
    if (copy.verify(chain, "localhost") != cCertStore::UNTRUSTED)
        return 26;
    if (!copyFile(argv[10], argv[6]))
        return 27;
    if (store.verify(chain, "localhost") != cCertStore::UNTRUSTED)
        return 28;
    copy.refresh();
    if (store.verify(chain, "localhost") != cCertStore::TRUSTED)
        return 29;
    if (!cFile::deleteFile(cString(argv[6])))
        return 30;
    copy.refresh();
    if (store.verify(chain, "localhost") != cCertStore::UNAVAILABLE)
        return 31;
    cOS::clearVirtualTime();
    return 0;
}

int main(int argc, char** argv)
{
    if (argc < 6)
        return 2;
    if (argc >= 11 && cString(argv[3]) == "/cache-test")
        return cacheTest(argv);
    uint16 port = 0;
    for (const char* p = argv[2]; *p; ++p)
        port = port * 10 + (*p - '0');
    cCertStore trust = argc > 6 && argv[6][0] ? cCertStore(cString(argv[6])) : cCertStore();
    cHttpClient client(trust);
    cHttpResponse result;
    cString target(argv[3]);
    if (target == cString("/post-test"))
    {
        const bool secure = argv[4][0] == '1';
        const cString host(argv[1]);
        client.setCookieHeader("a=1");
        client.post(secure, host, port, "/submit?keep=1", "q=a+b&item=%D7%90&item=%2B", result);
        if (result.code != cNetworkOperation::SUCCESS || result.status != 303 ||
            result.location != "/next" || result.body.getSize() != 0)
            return 35;
        client.post(secure, host, port, "/empty-form", "", result);
        if (result.code != cNetworkOperation::SUCCESS || result.status != 204)
            return 36;
        client.post(secure, host, port, "/submit", "bad\r\n", result);
        if (result.code != cNetworkOperation::INVALID_REQUEST || result.status != 0)
            return 37;
        client.get(secure, host, port, "/after-post", result);
        return result.code == cNetworkOperation::SUCCESS && result.status == 204 ? 0 : 38;
    }
    if (target == cString("/header-test"))
    {
        client.setCookieHeader(cString("a=1; b=two"));
        client.setAcceptLanguage(cString("en-US,en;q=0.9"));
        client.setImageRequest(true);
        client.get(false, cString(argv[1]), port, cString("/header-values"), result);
        if (result.code != cNetworkOperation::SUCCESS || result.status != 200)
            return 10;
        client.setCookieHeader(cString());
        client.setAcceptLanguage(cString());
        client.setImageRequest(false);
        client.get(false, cString(argv[1]), port, cString("/header-empty"), result);
        if (result.code != cNetworkOperation::SUCCESS || result.status != 200)
            return 11;
        client.setCookieHeader(cString("old=1"));
        bool rejected = false;
        XSTL_TRY
        {
            client.setCookieHeader(cString("bad\r\nInjected: yes"));
        }
        XSTL_CATCH(cException&)
        {
            rejected = true;
        }
        if (!rejected)
            return 12;
        rejected = false;
        XSTL_TRY
        {
            client.setAcceptLanguage(cString("en\nInjected: yes"));
        }
        XSTL_CATCH(cException&)
        {
            rejected = true;
        }
        if (!rejected)
            return 13;
        client.get(false, cString(argv[1]), port, cString("/header-empty"), result);
        if (result.certificateVerdict != cCertStore::NOT_CHECKED)
            return 17;
        return result.code == cNetworkOperation::SUCCESS && result.status == 200 ? 0 : 14;
    }
    if (target == cString("/diagnostic-sequence") && argc > 8)
    {
        client.get(true, cString(argv[1]), port, cString("/"), result);
        if (result.code != cNetworkOperation::SUCCESS ||
            result.certificateVerdict != cCertStore::TRUSTED)
            return 32;
        client.get(true, cString(argv[1]), port, cString("invalid"), result);
        if (result.code == cNetworkOperation::SUCCESS ||
            result.certificateVerdict != cCertStore::NOT_CHECKED)
            return 33;
        uint16 plainPort = 0;
        for (const char* p = argv[8]; *p; ++p)
            plainPort = plainPort * 10 + (*p - '0');
        client.get(false, cString(argv[1]), plainPort, cString("/"), result);
        return result.code == cNetworkOperation::SUCCESS &&
                       result.certificateVerdict == cCertStore::NOT_CHECKED
                   ? 0
                   : 34;
    }
    if (target == cString("/repeat"))
    {
        // Exceed the full 128-entry range of custom OpenSSL BIO type indices.
        for (uint i = 0; i < 140; ++i)
        {
            client.get(true, cString(argv[1]), port, cString("/"), result);
            if (result.code != cNetworkOperation::SUCCESS || result.status != 200 ||
                result.body.getSize() != 5)
                return 5;
        }
        return 0;
    }
    if (target == cString("/cancel"))
        client.cancel();
    cThread thread;
    bool interrupt = target == cString("/interrupt");
    if (interrupt)
        thread.execute(cancelLater, &client);
    const uint32 limit = target == "/small-limit" || target == "/small-exact" ? 100 : 4194304;
    client.get(argv[4][0] == '1', cString(argv[1]), port, target, result,
               target == cString("/timeout") ? 80 : 8000, limit);
    if (interrupt)
        thread.wait();
    cString actual = cString(uint32(result.code)) + cString(" ") + cString(result.status) +
                     cString(" ") + cString(uint32(result.body.getSize()));
    if (result.location.length())
        actual += cString(" ") + result.location;
    if (actual != cString(argv[5]))
        return 4;
    if (argc > 7)
    {
        cString expected(argv[7]);
        if (expected == "trusted" && result.certificateVerdict != cCertStore::TRUSTED)
            return 15;
        if (expected == "wrong-host" && result.certificateVerdict != cCertStore::WRONG_HOST)
            return 15;
        if (expected == "untrusted" && result.certificateVerdict != cCertStore::UNTRUSTED)
            return 15;
        if (expected == "unavailable" && result.certificateVerdict != cCertStore::UNAVAILABLE)
            return 15;
        if (expected == "not-checked" && result.certificateVerdict != cCertStore::NOT_CHECKED)
            return 15;
    }
    if (result.code == cNetworkOperation::CERTIFICATE && result.status != 0)
        return 16;

    if (target == "/dynamic")
        for (uint i = 0; i < result.body.getSize(); ++i)
            if (result.body[i] != uint8(i))
                return 39;
    if (target == "/exact" || target == "/small-exact")
        for (uint i = 0; i < result.body.getSize(); ++i)
            if (result.body[i] != 'x')
                return 40;
    if (result.code != cNetworkOperation::SUCCESS && result.headers.length())
        return 41;
    if (result.body.getSize() == 5)
        for (uint i = 0; i < 5; ++i)
            if (result.body[i] != "hello"[i])
                return 3;
    return 0;
}
