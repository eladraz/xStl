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
 * @file test_sandboxProcess.cpp
 * @brief Exercise sandbox readiness, IPC and failure handling.
 * @author Elad Raz
 */

#include "xStl/os/sandboxProcess.h"
#include "xStl/os/os.h"

#ifndef _WIN32
#include <unistd.h>
#endif
#define EXPECT(x) do { if (!(x)) return __LINE__; } while (0)

int main()
{
#ifndef _WIN32
    EXPECT(access(XSTL_FIXTURE, R_OK) == 0);
#endif
    cSandboxPolicy policy(cSandboxPolicy::AGENT);
    cSandboxProcess process;
    cBuffer request(1), reply;
    EXPECT(!process.isSandboxed() && !process.exchange(request, reply, 200));
    EXPECT(!process.start("../sandboxWorker", policy));
    policy.setProcessLimit(2);
    EXPECT(!process.start("sandboxWorker", policy));
    EXPECT(process.error() == cSandboxProcess::INVALID_POLICY);
    policy.setProcessLimit(1);
    EXPECT(!process.start("childProcessWorker", policy));
    EXPECT(process.error() == cSandboxProcess::SETUP_FAILED && !process.isSandboxed());
    policy.setMemoryLimit(256ULL * 1024 * 1024);
#ifdef __APPLE__
    EXPECT(!process.start("sandboxWorker", policy));
    EXPECT(process.error() == cSandboxProcess::UNSUPPORTED);
    policy.setMemoryLimit(0);
    EXPECT(!process.start("unsignedSandboxWorker", policy));
    EXPECT(process.error() == cSandboxProcess::SETUP_FAILED);
#endif
    policy.setCpuLimit(2000);
    EXPECT(process.start("sandboxWorker", policy));
    EXPECT(process.isSandboxed());
    request[0] = 1;
    EXPECT(process.exchange(request, reply, 2000));
    EXPECT(reply.getSize() == 1);
    if (reply[0] != 42) return 100 + reply[0];
    request.changeSize(256 * 1024);
    request[0] = 12;
    request[request.getSize()-1] = 37;
    EXPECT(process.exchange(request, reply, 3000));
    EXPECT(reply.getSize() == request.getSize() && reply[0] == 12 && reply[reply.getSize()-1] == 37);
    request.changeSize(1);
    request[0] = 2;
    EXPECT(!process.exchange(request, reply, 50));
    EXPECT(process.error() == cSandboxProcess::CHANNEL_FAILED && !process.isSandboxed());
    policy.setCpuLimit(1000);
    EXPECT(process.start("sandboxWorker", policy));
    uint64 start = cOS::getTickMilliseconds();
    EXPECT(!process.exchange(request, reply, 6000));
    EXPECT(cOS::getTickMilliseconds() - start < 5500);
    EXPECT(!process.isSandboxed());
    process.stop();
    return 0;
}
