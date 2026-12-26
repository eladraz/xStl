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

#ifndef XSTL_OS_CHILDPROCESS_H
#define XSTL_OS_CHILDPROCESS_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file childProcess.h
 * @brief Synchronous request and reply channel to a sibling executable.
 *
 * @details The parent starts a trusted worker and calls exchange(). The
 *    worker calls receive() and respond() on its standard streams. Reserve
 *    standard input and output for the protocol, including during startup.
 *
 * @author Elad Raz
 */
#include "xStl/data/string.h"
#include "xStl/data/sarray.h"

class cSandboxPolicy;

/**
 * @brief Own one worker process and its private channel.
 *
 * Each frame carries a four-byte big-endian length followed by up to
 * 1 MiB of data. Empty messages are valid. Serialize all operations on
 * an instance. The channel supports one outstanding request at a time.
 */
class cChildProcess
{
public:
    /**
     * @brief Create a channel with no running worker.
     */
    cChildProcess();

    /**
     * @brief Stop the worker and release the channel.
     */
    ~cChildProcess();

    /**
     * @brief Stop any previous worker and launch a trusted sibling executable.
     *
     * @param siblingName File name beside the current executable, without
     *    directory components. Use 1 to 255 printable ASCII characters with
     *    no spaces. Windows supplies a missing .exe suffix.
     * @return True if the process and channel were created. The worker may
     *    still fail during initialization.
     */
    bool start(const cString& siblingName);

    /**
     * @brief Send one request and wait for the complete reply.
     *
     * @param request Payload of at most 1 MiB.
     * @param reply Receives the payload only after the complete frame arrives.
     * @param timeoutMs Positive millisecond budget shared by sending and receiving.
     * @return True on success. A zero timeout, oversized frame, timeout or
     *    channel failure stops the worker and returns false. Call start()
     *    before retrying.
     */
    bool exchange(const cBuffer& request, cBuffer& reply, uint timeoutMs);

    /**
     * @brief Close the channel, terminate a running worker and wait for its exit.
     * Calling stop() on an idle channel has no effect.
     */
    void stop();

    /**
     * @brief Wait for the next request in the worker process.
     *
     * @param request Receives the complete request on success.
     * @return False on disconnect, invalid frame length or read failure.
     *    The worker should exit its request loop in that case.
     */
    static bool receive(cBuffer& request);

    /**
     * @brief Write a reply from the worker process.
     *
     * @param reply Payload of at most 1 MiB.
     * @return True if the entire frame was written.
     */
    static bool respond(const cBuffer& reply);

private:
    friend class cSandboxProcess;

    /**
     * @brief Launch the worker for the cSandboxProcess setup handshake.
     *
     * @param siblingName Trusted executable beside the parent.
     * @param policy Restrictions to install at launch or in the worker.
     * @return True when the channel is ready for the setup frame.
     */
    bool startRestricted(const cString& siblingName, const cSandboxPolicy& policy);
    cChildProcess(const cChildProcess&);
    cChildProcess& operator=(const cChildProcess&);
#if defined(_WIN32) || defined(WIN32)
    void* m_state;
#else
    int m_fd;
    int m_pid;
#endif
};

/** @} */

#endif
