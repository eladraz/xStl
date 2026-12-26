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
 * @file unixSandboxProcess.cpp
 * @brief Unix process limits and computation sandbox.
 * @author Elad Raz
 */

#include "xStl/os/sandboxProcess.h"
#include <sys/resource.h>
#include <unistd.h>
#include <errno.h>

#ifdef __APPLE__
#include <Security/Security.h>
#elif defined(__linux__)
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <signal.h>
#include <time.h>
#if defined(__has_include)
#if __has_include(<linux/landlock.h>) && defined(__NR_landlock_create_ruleset)
#include <linux/landlock.h>
#endif
#endif
#endif

namespace
{
    // Preserve any stricter inherited hard limit and reject a request
    // that would be truncated by the native rlim_t type.
    bool limitResource(int resource, uint64 value)
    {
        struct rlimit limits;
        if (getrlimit(resource, &limits) || (uint64)(rlim_t)value != value) return false;
        if (limits.rlim_max == RLIM_INFINITY || value < limits.rlim_max)
            limits.rlim_max = (rlim_t)value;
        limits.rlim_cur = limits.rlim_max;
        return setrlimit(resource, &limits) == 0;
    }

#ifdef __APPLE__
    // The signed worker gets App Sandbox at exec. Reject unsigned binaries,
    // inherited sandbox profiles and any extra entitlements, including JIT.
    bool signedWorker()
    {
        SecCodeRef code = NULL;
        SecStaticCodeRef image = NULL;
        CFDictionaryRef info = NULL;
        bool ok = SecCodeCopySelf(kSecCSDefaultFlags, &code) == errSecSuccess &&
                  SecCodeCheckValidity(code, kSecCSDefaultFlags, NULL) == errSecSuccess &&
                  SecCodeCopyStaticCode(code, kSecCSDefaultFlags, &image) == errSecSuccess &&
                  SecCodeCopySigningInformation(image, kSecCSSigningInformation, &info) == errSecSuccess;
        if (ok)
        {
            CFDictionaryRef entries = (CFDictionaryRef)CFDictionaryGetValue(info, kSecCodeInfoEntitlementsDict);
            CFNumberRef flags = (CFNumberRef)CFDictionaryGetValue(info, kSecCodeInfoFlags);
            int bits = 0;
            ok = entries && CFDictionaryGetCount(entries) == 1 &&
                 CFDictionaryGetValue(entries, CFSTR("com.apple.security.app-sandbox")) == kCFBooleanTrue &&
                 flags && CFNumberGetValue(flags, kCFNumberIntType, &bits) &&
                 (bits & kSecCodeSignatureRuntime);
        }
        if (info) CFRelease(info);
        if (image) CFRelease(image);
        if (code) CFRelease(code);
        return ok;
    }
#endif

#ifdef __linux__
    bool restrictFiles()
    {
        // Seccomp denies path operations on every supported kernel. Add
        // Landlock's filesystem restrictions where the LSM is enabled.
#ifdef LANDLOCK_CREATE_RULESET_VERSION
        long abi = syscall(__NR_landlock_create_ruleset, NULL, 0, LANDLOCK_CREATE_RULESET_VERSION);
        if (abi < 0) return errno == ENOSYS || errno == EOPNOTSUPP;
        struct landlock_ruleset_attr rules = {};
        rules.handled_access_fs = (LANDLOCK_ACCESS_FS_MAKE_SYM << 1) - 1;
#ifdef LANDLOCK_ACCESS_FS_REFER
        if (abi >= 2) rules.handled_access_fs |= LANDLOCK_ACCESS_FS_REFER;
#endif
#ifdef LANDLOCK_ACCESS_FS_TRUNCATE
        if (abi >= 3) rules.handled_access_fs |= LANDLOCK_ACCESS_FS_TRUNCATE;
#endif
        int fd = (int)syscall(__NR_landlock_create_ruleset, &rules, sizeof(rules), 0);
        if (fd < 0) return false;
        bool restricted = syscall(__NR_landlock_restrict_self, fd, 0) == 0;
        close(fd);
        return restricted;
#else
        return true;
#endif
    }

    bool restrictCalls()
    {
#if defined(__x86_64__) || (defined(__aarch64__) && defined(__AARCH64EL__))
#if defined(__x86_64__)
        const unsigned int arch = AUDIT_ARCH_X86_64;
#else
        const unsigned int arch = AUDIT_ARCH_AARCH64;
#endif
        // Only the two inherited channel endpoints remain open. No opening
        // descriptors, spawning threads, loading code or changing the policy.
#define XSTL_ALLOW(call) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K, __NR_##call, 0, 1), \
                         BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_ALLOW)
        struct sock_filter rules[] = {
            BPF_STMT(BPF_LD|BPF_W|BPF_ABS, offsetof(struct seccomp_data, arch)),
            BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K, arch, 1, 0),
            BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_KILL_PROCESS),
            BPF_STMT(BPF_LD|BPF_W|BPF_ABS, offsetof(struct seccomp_data, nr)),
            XSTL_ALLOW(read), XSTL_ALLOW(write), XSTL_ALLOW(sendto), XSTL_ALLOW(close),
            XSTL_ALLOW(exit), XSTL_ALLOW(exit_group), XSTL_ALLOW(rt_sigreturn),
            XSTL_ALLOW(clock_gettime), XSTL_ALLOW(clock_nanosleep), XSTL_ALLOW(getrandom),
            XSTL_ALLOW(brk), XSTL_ALLOW(munmap), XSTL_ALLOW(madvise), XSTL_ALLOW(futex),
            XSTL_ALLOW(getpid), XSTL_ALLOW(gettid), XSTL_ALLOW(sched_yield),
            BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K, __NR_mmap, 1, 0),
            BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K, __NR_mprotect, 0, 3),
            BPF_STMT(BPF_LD|BPF_W|BPF_ABS, offsetof(struct seccomp_data, args[2])),
            BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K, PROT_EXEC, 1, 0),
            BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_ALLOW),
            BPF_STMT(BPF_RET|BPF_K, SECCOMP_RET_ERRNO | EPERM)
        };
#undef XSTL_ALLOW
        struct sock_fprog filter = { (unsigned short)(sizeof(rules)/sizeof(rules[0])), rules };
        return syscall(__NR_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, &filter) == 0;
#else
        return false;
#endif
    }
#endif
}

bool cChildProcess::startRestricted(const cString& name, const cSandboxPolicy&)
{
    // The trusted worker installs its policy in enter(), before acknowledging
    // setup. The launcher sends no application data during this phase.
    return start(name);
}

// Run in the worker before acknowledging the policy. Install resource
// limits before the Linux system-call filter, which also restricts the
// setup calls themselves. macOS applies the signed profile at launch.
bool xstlEnterSandbox(const cSandboxPolicy& policy)
{
    if (policy.processLimit() != 1 || !limitResource(RLIMIT_CORE, 0)) return false;
#if defined(__APPLE__)
    if (policy.memoryLimit() || policy.cpuLimit() % 1000 || !signedWorker()) return false;
    if (policy.cpuLimit() && !limitResource(RLIMIT_CPU, policy.cpuLimit() / 1000)) return false;
    return limitResource(RLIMIT_NPROC, 0);
#elif defined(__linux__)
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) return false;
    if (policy.memoryLimit() && !limitResource(RLIMIT_AS, policy.memoryLimit())) return false;
    if (policy.cpuLimit())
    {
                // Charge CPU consumed by the process. Waiting for requests does
                // not consume the worker's execution budget.
        struct sigevent event = {};
        event.sigev_notify = SIGEV_SIGNAL;
        event.sigev_signo = SIGKILL;
        timer_t timer;
        if (timer_create(CLOCK_PROCESS_CPUTIME_ID, &event, &timer)) return false;
        struct itimerspec timeout = {};
        timeout.it_value.tv_sec = policy.cpuLimit() / 1000;
        timeout.it_value.tv_nsec = (policy.cpuLimit() % 1000) * 1000000;
        if (timer_settime(timer, 0, &timeout, NULL)) return false;
    }
    if (!restrictFiles()) return false;
#ifdef __NR_close_range
    if (syscall(__NR_close_range, 2U, ~0U, 0)) return false;
#else
    return false;
#endif
    return restrictCalls();
#else
    return false;
#endif
}
