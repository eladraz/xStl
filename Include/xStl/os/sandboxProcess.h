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

#ifndef XSTL_OS_SANDBOXPROCESS_H
#define XSTL_OS_SANDBOXPROCESS_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file sandboxProcess.h
 * @brief Resource limits and startup protocol for computation workers.
 *
 * @details The host supplies a trusted sibling executable that calls
 *    cSandboxProcess::enter() at startup. The host must broker and
 *    validate requests for external resources.
 *
 * @author Elad Raz
 */

#include "xStl/os/childProcess.h"

/**
 * @brief Describe the profile and lifetime limits for one worker.
 *
 * All profiles use the same computation permissions. The default policy
 * allows one process with no explicit CPU or memory limit. Setters store
 * the request. cSandboxProcess::start() validates it for the host.
 */
class cSandboxPolicy
{
public:
    /**
     * @brief Identify the worker role in the startup handshake.
     */
    enum Profile
    {
        COMPUTE, ///< General computation, the default profile.
        SCRIPT, ///< Script processing.
        RENDERER, ///< Rendering.
        IMAGE_DECODER, ///< Image decoding.
        AGENT ///< Agent computation.
    };

    /**
     * @brief Create a policy with the default resource limits.
     * @param profile Role echoed by the worker during startup.
     */
    explicit cSandboxPolicy(Profile profile = COMPUTE)
        : m_profile(profile), m_memory(0), m_cpu(0), m_processes(1) {}

    /**
     * @brief Set the worker memory limit.
     * @param bytes Maximum address space on Linux or process commit on
     *    Windows. Zero leaves the limit unset. macOS accepts only zero.
     */
    void setMemoryLimit(uint64 bytes) { m_memory = bytes; }

    /**
     * @brief Limit cumulative CPU time over the worker lifetime.
     * @param milliseconds Budget in milliseconds, up to 4294967295. Zero
     *    leaves the limit unset. macOS requires whole seconds.
     */
    void setCpuLimit(uint milliseconds) { m_cpu = milliseconds; }

    /**
     * @brief Set the maximum number of processes.
     * @param count The only supported value is one, including the worker.
     */
    void setProcessLimit(uint count) { m_processes = count; }

    /**
     * @brief Read the configured worker role.
     * @return The requested worker role.
     */
    Profile profile() const { return m_profile; }

    /**
     * @brief Read the configured memory limit in bytes.
     * @return The requested memory limit in bytes, or zero for no explicit limit.
     */
    uint64 memoryLimit() const { return m_memory; }

    /**
     * @brief Read the configured CPU budget in milliseconds.
     * @return The requested CPU budget in milliseconds, or zero for no explicit limit.
     */
    uint cpuLimit() const { return m_cpu; }

    /**
     * @brief Read the configured process limit including the worker.
     * @return The requested process limit including the worker.
     */
    uint processLimit() const { return m_processes; }

private:
    Profile m_profile;
    uint64 m_memory;
    uint m_cpu, m_processes;
};

/**
 * @brief Manage a trusted worker that acknowledges its restrictions before use.
 *
 * The parent calls start(), then exchange() for each request. The worker
 * calls enter() once, then cChildProcess::receive() and
 * cChildProcess::respond(). Serialize calls on each parent instance.
 * A failed setup leaves no active channel.
 */
class cSandboxProcess
{
public:
    /**
     * @brief Outcome recorded by the most recent parent operation.
     */
    enum Error
    {
        SUCCESS, ///< The worker acknowledged setup and the channel is ready.
        INVALID_POLICY, ///< Invalid policy, empty worker name or zero setup timeout.
        UNSUPPORTED, ///< The platform or a requested limit is unsupported.
        LAUNCH_FAILED, ///< The process or its channel could not be created.
        SETUP_FAILED, ///< The setup exchange failed or the acknowledgement was invalid.
        CHANNEL_FAILED, ///< A request or reply failed and the channel was closed.
        NOT_RUNNING ///< No worker is ready to accept requests.
    };

    /**
     * @brief Create an idle instance with error() equal to NOT_RUNNING.
     */
    cSandboxProcess();

    /**
     * @brief Stop any running worker and release its resources.
     */
    ~cSandboxProcess();

    /**
     * @brief Stop the old worker, launch a new one and wait for setup.
     *
     * @param siblingName Worker file name as accepted by cChildProcess::start().
     * @param policy Profile and resource limits for the new worker.
     * @param timeoutMs Positive millisecond budget for the setup exchange
     *    after launch. Defaults to 5000.
     * @return True once the worker acknowledges the requested profile.
     *    On failure, consult error() before calling stop() or exchange().
     */
    bool start(const cString& siblingName, const cSandboxPolicy& policy = cSandboxPolicy(),
               uint timeoutMs = 5000);

    /**
     * @brief Send a request to a worker that completed setup.
     *
     * @param request Application payload, at most 1 MiB.
     * @param reply Receives the complete response on success.
     * @param timeoutMs Positive millisecond budget for both directions.
     * @return False if no worker is ready or if the channel fails. A failed
     *    transfer stops the worker and sets CHANNEL_FAILED.
     */
    bool exchange(const cBuffer& request, cBuffer& reply, uint timeoutMs);

    /**
     * @brief Stop the worker, clear readiness and set NOT_RUNNING.
     */
    void stop();

    /**
     * @brief Check whether the worker completed the setup handshake.
     * @return True after setup until stop() or a failed exchange. This flag
     *    does not probe whether the process is still alive.
     */
    bool isSandboxed() const { return m_ready; }

    /**
     * @brief Read the current channel status.
     * @return The last recorded Error value.
     */
    Error error() const { return m_error; }

    /**
     * @brief Receive the policy, apply or verify it and acknowledge setup.
     *
     * Call this first in the trusted worker's single-threaded main function.
     * The call consumes the startup frame on standard input.
     * @return True when the worker may begin processing application frames.
     *    Exit the worker immediately on failure.
     */
    static bool enter();

private:
    cChildProcess m_child;
    bool m_ready;
    Error m_error;
    cSandboxProcess(const cSandboxProcess&);
    cSandboxProcess& operator=(const cSandboxProcess&);
};

/** @} */

#endif
