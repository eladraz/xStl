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

// System headers come before xStl/types.h ('uint' macro clash)
#include <sys/types.h>
#include <sys/resource.h>
#ifdef __linux__
#include <sys/sysinfo.h>
#endif
#include <sys/time.h>
#include <sys/times.h>
#include <sys/utsname.h>
#include <sys/syscall.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <sched.h>
#include <limits.h>
#ifdef __APPLE__
#include <stdlib.h>
#include <mach-o/dyld.h>
#include <sys/random.h>
#include <sys/sysctl.h>
#endif

#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/list.h"
#include "xStl/os/posixProcess.h"

// The host environment block (POSIX environ)
extern char** environ;

// Host errno as the negative result convention of cPosixProcess
#define POSIX_RESULT_ERRNO() (-(int)errno)

// Fills 'field' from a NUL terminated host field, at most FIELD_SIZE - 1 bytes
static void copyUtsField(char* field, const char* source)
{
    strncpy(field, source, cPosixUtsName::FIELD_SIZE - 1);
    field[cPosixUtsName::FIELD_SIZE - 1] = 0;
}

#ifdef __APPLE__
// The Linux flags of getrandom (the interface's values, not Darwin's)
#define DARWIN_GRND_NONBLOCK (0x0001) // GRND_NONBLOCK
#define DARWIN_GRND_RANDOM (0x0002)   // GRND_RANDOM

// The Linux struct sysinfo (64-bit layout, 112 bytes), the record sysinfo fills
struct cDarwinSysinfo
{
    int64 uptime;
    uint64 loads[3];
    uint64 totalram;
    uint64 freeram;
    uint64 sharedram;
    uint64 bufferram;
    uint64 totalswap;
    uint64 freeswap;
    uint16 procs;
    uint64 totalhigh;
    uint64 freehigh;
    uint32 memUnit;
};
typedef char darwinSysinfoSizeCheck[(sizeof(cDarwinSysinfo) == 112) ? 1 : -1];

// A numeric sysctl of 4 or 8 bytes. 0, or -errno.
static int darwinSysctl(const char* name, uint64& value)
{
    uint64 raw = 0;
    size_t size = sizeof(raw);
    if (sysctlbyname(name, &raw, &size, NULL, 0) != 0)
    {
        return -errno;
    }
    if (size == sizeof(uint32))
    {
        uint32 small = 0;
        memcpy(&small, &raw, sizeof(small));
        value = small;
    }
    else
    {
        value = raw;
    }
    return 0;
}

// sysinfo for Darwin, as the Linux record. Darwin has no sysinfo(2): uptime is
// the time since kern.boottime, totalram is hw.memsize, freeram counts only the
// free pages (vm.page_free_count, so inactive and purgeable memory is not
// free), procs is kern.num_tasks (0 when absent), and loads are scaled by 65536
// as on Linux. The shared, buffer and swap figures are 0. 0 or -errno.
static int darwinSysinfo(void* buf)
{
    cDarwinSysinfo out;
    memset(&out, 0, sizeof(out));
    struct timeval boot;
    size_t size = sizeof(boot);
    if (sysctlbyname("kern.boottime", &boot, &size, NULL, 0) != 0)
    {
        return -errno;
    }
    out.uptime = (int64)time(NULL) - (int64)boot.tv_sec;

    uint64 pageSize = 0;
    uint64 freePages = 0;
    int status = darwinSysctl("hw.memsize", out.totalram);
    if (status == 0)
    {
        status = darwinSysctl("hw.pagesize", pageSize);
    }
    if (status == 0)
    {
        status = darwinSysctl("vm.page_free_count", freePages);
    }
    if (status != 0)
    {
        return status;
    }
    out.freeram = freePages * pageSize;

    uint64 tasks = 0;
    if (darwinSysctl("kern.num_tasks", tasks) == 0)
    {
        out.procs = (uint16)tasks;
    }
    double average[3] = { 0.0, 0.0, 0.0 };
    if (getloadavg(average, 3) == 3)
    {
        for (int i = 0; i < 3; i++)
        {
            out.loads[i] = (uint64)(average[i] * 65536.0);
        }
    }
    out.memUnit = 1;
    memcpy(buf, &out, sizeof(out));
    return 0;
}

// sched_getaffinity for Darwin: the mask has one bit for each CPU of hw.ncpu
// (Darwin has no affinity). The bytes written are returned, or -errno.
static int64 darwinSchedGetAffinity(void* buf, uint64 length)
{
    uint64 cpus = 0;
    int status = darwinSysctl("hw.ncpu", cpus);
    if (status != 0)
    {
        return status;
    }
    uint64 bytes = (cpus + 7) / 8;
    if (bytes > length)
    {
        return -(int64)EINVAL;
    }
    unsigned char* mask = static_cast<unsigned char*>(buf);
    memset(mask, 0, (size_t)bytes);
    for (uint64 cpu = 0; cpu < cpus; cpu++)
    {
        mask[cpu / 8] = (unsigned char)(mask[cpu / 8] | (1u << (cpu % 8)));
    }
    return (int64)bytes;
}

// getrandom for Darwin: getentropy(3) takes at most 256 bytes per call, so the
// request is filled in chunks. The flags are checked as on Linux; the blocking
// choice changes nothing, as getentropy never blocks.
static int64 darwinGetRandom(void* buf, uint64 length, uint flags)
{
    if ((flags & ~(uint)(DARWIN_GRND_NONBLOCK | DARWIN_GRND_RANDOM)) != 0)
    {
        return -(int64)EINVAL;
    }
    unsigned char* out = static_cast<unsigned char*>(buf);
    uint64 done = 0;
    while (done < length)
    {
        uint64 left = length - done;
        size_t chunk = (left > 256) ? 256 : (size_t)left;
        if (getentropy(out + done, chunk) != 0)
        {
            return -(int64)errno;
        }
        done += chunk;
    }
    return (int64)done;
}
#endif

int64 cPosixProcess::getPid()
{
    return (int64)getpid();
}

int64 cPosixProcess::getPpid()
{
    return (int64)getppid();
}

int64 cPosixProcess::getUid()
{
    return (int64)getuid();
}

int64 cPosixProcess::getEuid()
{
    return (int64)geteuid();
}

int64 cPosixProcess::getGid()
{
    return (int64)getgid();
}

int64 cPosixProcess::getEgid()
{
    return (int64)getegid();
}

int cPosixProcess::kill(int64 pid, int sig)
{
    if (::kill((pid_t)pid, sig) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return 0;
}

int cPosixProcess::setDisposition(int sig, int disposition)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    sigemptyset(&action.sa_mask);
    action.sa_handler = (disposition == DISPOSITION_IGNORE) ? SIG_IGN : SIG_DFL;
    if (sigaction(sig, &action, NULL) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return 0;
}

int cPosixProcess::raiseDefault(int sig)
{
    int result = setDisposition(sig, DISPOSITION_DEFAULT);
    if (result != 0)
    {
        return result;
    }

    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, sig);
    if (sigprocmask(SIG_UNBLOCK, &set, NULL) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    if (raise(sig) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return 0;
}

int cPosixProcess::uname(cPosixUtsName& name)
{
    struct utsname host;
    if (::uname(&host) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    copyUtsField(name.sysname, host.sysname);
    copyUtsField(name.nodename, host.nodename);
    copyUtsField(name.release, host.release);
    copyUtsField(name.version, host.version);
    copyUtsField(name.machine, host.machine);
#ifdef __USE_GNU
    copyUtsField(name.domainname, host.domainname);
#else
    name.domainname[0] = 0;
#endif
    return 0;
}

int cPosixProcess::getRlimit(int resource, uint64& current, uint64& maximum)
{
    struct rlimit limit;
#if defined(__GLIBC__)
    // glibc declares the resource as an enum in C++ builds
    int status = getrlimit((__rlimit_resource_t)resource, &limit);
#else
    int status = getrlimit(resource, &limit);
#endif
    if (status != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    current = (uint64)limit.rlim_cur;
    maximum = (uint64)limit.rlim_max;
    return 0;
}

int cPosixProcess::getRusage(int who, void* buf)
{
    if (getrusage(who, (struct rusage*)buf) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return 0;
}

int64 cPosixProcess::times(void* buf)
{
    clock_t ticks = ::times((struct tms*)buf);
    if (ticks == (clock_t)-1)
    {
        return POSIX_RESULT_ERRNO();
    }
    return (int64)ticks;
}

int cPosixProcess::sysinfo(void* buf)
{
#ifdef __linux__
    if (::sysinfo((struct sysinfo*)buf) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return 0;
#elif defined(__APPLE__)
    return darwinSysinfo(buf);
#else
    (void)buf;
    return -ENOSYS;
#endif
}

int64 cPosixProcess::schedGetAffinity(void* buf, uint64 length)
{
#ifdef __linux__
    long ret = syscall(SYS_sched_getaffinity, 0, (size_t)length, buf);
    if (ret < 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return (int64)ret;
#elif defined(__APPLE__)
    return darwinSchedGetAffinity(buf, length);
#else
    (void)buf;
    (void)length;
    return -ENOSYS;
#endif
}

int cPosixProcess::schedYield()
{
    if (sched_yield() != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return 0;
}

int cPosixProcess::clockGetTime(int clockId, int64& seconds,
                                int64& nanoseconds)
{
    struct timespec now;
    if (clock_gettime((clockid_t)clockId, &now) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    seconds = (int64)now.tv_sec;
    nanoseconds = (int64)now.tv_nsec;
    return 0;
}

int cPosixProcess::clockGetRes(int clockId, int64& seconds,
                               int64& nanoseconds)
{
    struct timespec resolution;
    if (clock_getres((clockid_t)clockId, &resolution) != 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    seconds = (int64)resolution.tv_sec;
    nanoseconds = (int64)resolution.tv_nsec;
    return 0;
}

int cPosixProcess::sleep(int clockId, int flags, int64 seconds,
                         int64 nanoseconds, int64* remainingSeconds,
                         int64* remainingNanoseconds)
{
#ifdef __linux__
    struct timespec request;
    struct timespec remaining;
    request.tv_sec = (time_t)seconds;
    request.tv_nsec = (long)nanoseconds;
    remaining.tv_sec = 0;
    remaining.tv_nsec = 0;

    int hostFlags = (flags & SLEEP_ABSOLUTE) ? TIMER_ABSTIME : 0;
    // clock_nanosleep returns the error number itself, not -1 with errno
    int error = clock_nanosleep((clockid_t)clockId, hostFlags, &request,
                                &remaining);
    if (error != 0)
    {
        if (remainingSeconds != NULL && remainingNanoseconds != NULL)
        {
            *remainingSeconds = (int64)remaining.tv_sec;
            *remainingNanoseconds = (int64)remaining.tv_nsec;
        }
        return -error;
    }
    return 0;
#elif defined(__APPLE__)
    // Darwin has no clock_nanosleep. A relative sleep is nanosleep(2), which
    // stores the remaining time on EINTR. An absolute sleep reads the clock and
    // sleeps for the difference until the target is reached, as clock_nanosleep
    // with TIMER_ABSTIME does; an EINTR is reported without a remaining time.
    struct timespec request;
    request.tv_sec = (time_t)seconds;
    request.tv_nsec = (long)nanoseconds;
    if (nanoseconds < 0 || nanoseconds >= 1000000000LL || seconds < 0)
    {
        return -EINVAL;
    }
    struct timespec remaining;
    remaining.tv_sec = 0;
    remaining.tv_nsec = 0;
    int error = 0;
    if ((flags & SLEEP_ABSOLUTE) == 0)
    {
        if (nanosleep(&request, &remaining) == 0)
        {
            return 0;
        }
        error = errno;
    }
    else
    {
        for (;;)
        {
            struct timespec now;
            if (clock_gettime((clockid_t)clockId, &now) != 0)
            {
                error = errno;
                break;
            }
            if (now.tv_sec > request.tv_sec ||
                (now.tv_sec == request.tv_sec && now.tv_nsec >= request.tv_nsec))
            {
                return 0;
            }
            struct timespec step;
            step.tv_sec = request.tv_sec - now.tv_sec;
            step.tv_nsec = request.tv_nsec - now.tv_nsec;
            if (step.tv_nsec < 0)
            {
                step.tv_sec--;
                step.tv_nsec += 1000000000L;
            }
            if (nanosleep(&step, &remaining) == 0)
            {
                continue;
            }
            error = errno;
            remaining.tv_sec = 0;
            remaining.tv_nsec = 0;
            break;
        }
    }
    if (remainingSeconds != NULL && remainingNanoseconds != NULL)
    {
        *remainingSeconds = (int64)remaining.tv_sec;
        *remainingNanoseconds = (int64)remaining.tv_nsec;
    }
    return -error;
#else
    (void)clockId; (void)flags; (void)seconds; (void)nanoseconds;
    (void)remainingSeconds; (void)remainingNanoseconds;
    return -ENOSYS;
#endif
}

int64 cPosixProcess::getRandom(void* buf, uint64 length, uint flags)
{
#ifdef __linux__
    long ret = syscall(SYS_getrandom, buf, (size_t)length, flags);
    if (ret < 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    return (int64)ret;
#elif defined(__APPLE__)
    return darwinGetRandom(buf, length, flags);
#else
    (void)buf;
    (void)length;
    (void)flags;
    return -ENOSYS;
#endif
}

int64 cPosixProcess::executablePath(char* buf, uint64 length)
{
    char path[PATH_MAX];
#if defined(__APPLE__)
    char raw[PATH_MAX];
    uint32_t rawLength = sizeof(raw);
    if (_NSGetExecutablePath(raw, &rawLength) != 0)
    {
        return -(int64)ENAMETOOLONG;
    }
    if (realpath(raw, path) == NULL)
    {
        return POSIX_RESULT_ERRNO();
    }
    const uint64 count = strlen(path);
#elif defined(__linux__)
    const ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n < 0)
    {
        return POSIX_RESULT_ERRNO();
    }
    if ((size_t)n >= sizeof(path) - 1)
    {
        return -(int64)ENAMETOOLONG;
    }
    path[n] = 0;
    const uint64 count = (uint64)n;
#else
    (void)buf;
    (void)length;
    (void)path;
    return -(int64)ENOSYS;
#endif
    if (count + 1 > length)
    {
        return -(int64)ENAMETOOLONG;
    }
    memcpy(buf, path, count + 1);
    return (int64)count;
}

int cPosixProcess::getEnvironment(cList<cString>& out)
{
    out.removeAll();
    if (environ == NULL)
    {
        return 0;
    }
    for (char** entry = environ; *entry != NULL; entry++)
    {
        out.append(cString(*entry));
    }
    return 0;
}

int cPosixProcess::execve(const char* path, char* const* argv, char* const* envp)
{
    ::execve(path, argv, envp);
    return POSIX_RESULT_ERRNO();
}
