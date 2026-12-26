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
 * @file sandboxProcess.cpp
 * @brief Launch protocol for restricted computation workers.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/os/sandboxProcess.h"

bool xstlEnterSandbox(const cSandboxPolicy& policy);

namespace
{
    // Versioned, fixed-width bootstrap frame. Never send application input
    // before the trusted worker acknowledges successful kernel enforcement.
    const uint POLICY_SIZE = 18;
    const uint VERSION = 1;

    bool valid(const cSandboxPolicy& policy)
    {
        return policy.profile() >= cSandboxPolicy::COMPUTE &&
               policy.profile() <= cSandboxPolicy::AGENT &&
               policy.processLimit() == 1 && policy.cpuLimit() <= 0xffffffffULL;
    }

    // Integers in the policy frame are big-endian. Fixed field widths
    // keep its layout independent of pointer size and compiler padding.
    void put(cBuffer& frame, uint offset, uint64 value, uint size)
    {
        while (size)
        {
            frame[offset + --size] = (uint8)value;
            value >>= 8;
        }
    }

    uint64 get(const cBuffer& frame, uint offset, uint size)
    {
        uint64 value = 0;
        for (uint i = 0; i < size; ++i) value = (value << 8) | frame[offset+i];
        return value;
    }
}

cSandboxProcess::cSandboxProcess() : m_ready(false), m_error(NOT_RUNNING) {}
cSandboxProcess::~cSandboxProcess() { stop(); }

bool cSandboxProcess::start(const cString& siblingName, const cSandboxPolicy& policy, uint timeoutMs)
{
    stop();
    m_error = INVALID_POLICY;
    if (!valid(policy) || !timeoutMs || !siblingName.length()) return false;
    m_error = UNSUPPORTED;
#if defined(__APPLE__)
    // Darwin's RLIMIT_AS is advisory. Never claim a hard memory ceiling.
    if (policy.memoryLimit() || policy.cpuLimit() % 1000) return false;
#elif !defined(XSTL_WINDOWS) && !defined(__linux__)
    return false;
#endif
    m_error = LAUNCH_FAILED;
    if (!m_child.startRestricted(siblingName, policy)) return false;
    // The header contains the magic, version, profile and process count.
    // The remaining 12 bytes carry the memory and CPU limits. The child
    // must echo the version and profile before exchange() becomes usable.
    cBuffer frame(POLICY_SIZE), reply;
    frame[0] = 'X'; frame[1] = 'S'; frame[2] = 'P'; frame[3] = VERSION;
    frame[4] = (uint8)policy.profile();
    frame[5] = (uint8)policy.processLimit();
    put(frame, 6, policy.memoryLimit(), 8);
    put(frame, 14, policy.cpuLimit(), 4);
    m_error = SETUP_FAILED;
    if (!m_child.exchange(frame, reply, timeoutMs) || reply.getSize() != 4 ||
        reply[0] != 'O' || reply[1] != 'K' || reply[2] != VERSION || reply[3] != frame[4])
    {
        m_child.stop();
        return false;
    }
    m_ready = true;
    m_error = SUCCESS;
    return true;
}

// Worker side of start(). Read only the bootstrap frame before applying
// the platform restrictions. On failure the worker must exit without replying.
bool cSandboxProcess::enter()
{
    cBuffer frame;
    if (!cChildProcess::receive(frame) || frame.getSize() != POLICY_SIZE ||
        frame[0] != 'X' || frame[1] != 'S' || frame[2] != 'P' ||
        frame[3] != VERSION || frame[4] > cSandboxPolicy::AGENT) return false;
    cSandboxPolicy policy((cSandboxPolicy::Profile)frame[4]);
    policy.setProcessLimit(frame[5]);
    policy.setMemoryLimit(get(frame, 6, 8));
    policy.setCpuLimit((uint)get(frame, 14, 4));
    if (!valid(policy) || !xstlEnterSandbox(policy)) return false;
    cBuffer reply(4);
    reply[0] = 'O'; reply[1] = 'K'; reply[2] = VERSION; reply[3] = frame[4];
    return cChildProcess::respond(reply);
}

bool cSandboxProcess::exchange(const cBuffer& request, cBuffer& reply, uint timeoutMs)
{
    if (!m_ready)
    {
        m_error = NOT_RUNNING;
        return false;
    }
    // A failed transfer may leave the two sides at different frame
    // boundaries. Discard the channel and require a fresh handshake.
    if (m_child.exchange(request, reply, timeoutMs)) return true;
    stop();
    m_error = CHANNEL_FAILED;
    return false;
}

void cSandboxProcess::stop()
{
    m_ready = false;
    m_child.stop();
    m_error = NOT_RUNNING;
}
