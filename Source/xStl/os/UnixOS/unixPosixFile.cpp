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

/*
 * unixPosixFile.cpp
 *
 * Unix implementation of cPosixFile: each call wraps one libc call and
 * returns its result, or -errno when it failed. Where the system lacks a
 * call (pipe2, dup3, ppoll, fdatasync, fallocate, fadvise on Darwin), it is
 * built from the nearest calls and fcntl commands.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come before xStl/types.h ('uint' macro clash)
#include <sys/types.h>
#include <sys/uio.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#ifdef __linux__
#include <sys/eventfd.h>
#endif
#include <unistd.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <limits.h>
#endif

#include "xStl/types.h"
#include "xStl/os/posixFile.h"

// posix_fadvise(2) advice values, for C libraries that do not define them
#ifndef POSIX_FADV_NORMAL
#define POSIX_FADV_NORMAL     0 // POSIX_FADV_NORMAL
#define POSIX_FADV_RANDOM     1 // POSIX_FADV_RANDOM
#define POSIX_FADV_SEQUENTIAL 2 // POSIX_FADV_SEQUENTIAL
#define POSIX_FADV_WILLNEED   3 // POSIX_FADV_WILLNEED
#define POSIX_FADV_DONTNEED   4 // POSIX_FADV_DONTNEED
#define POSIX_FADV_NOREUSE    5 // POSIX_FADV_NOREUSE
#endif

// A libc result (-1 with errno on failure) as the -errno convention. errno is
// read before anything else runs.
static int64 posixResult(long long result)
{
    return (result < 0) ? -(int64)errno : (int64)result;
}

// Copy a cPosixIoVec array into host iovecs. False when count is out of range.
static bool toHostIovec(const cPosixIoVec* iov, int count,
                        struct iovec* host)
{
    if (count < 0 || count > cPosixFile::MAX_IOVECS)
    {
        return false;
    }
    for (int i = 0; i < count; i++)
    {
        host[i].iov_base = iov[i].base;
        host[i].iov_len = (size_t)iov[i].length;
    }
    return true;
}

#ifdef __APPLE__
// Darwin services that have no direct libc call. The fcntl(2) commands below
// are written as numbers, from the public documentation of each command.
enum {
    DARWIN_F_PREALLOCATE    = 42,   // F_PREALLOCATE
    DARWIN_F_RDADVISE       = 44,   // F_RDADVISE
    DARWIN_F_FULLFSYNC      = 51,   // F_FULLFSYNC
    DARWIN_F_PEOFPOSMODE    = 3,    // F_PEOFPOSMODE: allocate after the end of file
    DARWIN_F_ALLOCATECONTIG = 0x2,  // F_ALLOCATECONTIG: prefer contiguous blocks
    DARWIN_F_ALLOCATEALL    = 0x4,  // F_ALLOCATEALL: all of the request or none
    DARWIN_F_GETPATH        = 50,   // F_GETPATH: the path of the file of a descriptor
    DARWIN_F_PUNCHHOLE      = 99    // F_PUNCHHOLE: free a range of a file (APFS)
};

// The FALLOC_FL_* modes of Linux, which fallocate takes on every host
enum {
    FALLOC_MODE_KEEP_SIZE  = 0x1,   // FALLOC_FL_KEEP_SIZE
    FALLOC_MODE_PUNCH_HOLE = 0x2    // FALLOC_FL_PUNCH_HOLE (needs KEEP_SIZE)
};

// Argument of F_PUNCHHOLE (same layout as the system's fpunchhole_t)
struct cDarwinPunchHole
{
    uint32 flags;
    uint32 reserved;
    int64 offset;
    int64 length;
};

// Argument of F_PREALLOCATE (same layout as the system's fstore_t)
struct cDarwinFStore
{
    uint32 flags;
    int32 posMode;
    int64 offset;
    int64 length;
    int64 bytesAllocated;
};

// Argument of F_RDADVISE (same layout as the system's radvisory)
struct cDarwinRadvisory
{
    int64 offset;
    int32 count;
};

// Set or clear FD_CLOEXEC. False with errno set on failure.
static bool darwinSetCloseOnExec(int fd, bool enable)
{
    return fcntl(fd, F_SETFD, enable ? FD_CLOEXEC : 0) != -1;
}

// Set O_NONBLOCK on top of the current status flags. False with errno set on
// failure.
static bool darwinEnableNonBlock(int fd)
{
    int status = fcntl(fd, F_GETFL, 0);
    if (status == -1)
    {
        return false;
    }
    return fcntl(fd, F_SETFL, status | O_NONBLOCK) != -1;
}

// pipe2 as pipe followed by fcntl. The flags are applied before the descriptors
// are returned; a failure closes both ends.
static int64 darwinPipe2(int fds[2], int flags)
{
    if ((flags & ~(O_CLOEXEC | O_NONBLOCK)) != 0)
    {
        return -(int64)EINVAL;
    }
    if (pipe(fds) != 0)
    {
        return -(int64)errno;
    }
    for (int i = 0; i < 2; i++)
    {
        bool ok = true;
        if ((flags & O_CLOEXEC) != 0)
        {
            ok = darwinSetCloseOnExec(fds[i], true);
        }
        if (ok && (flags & O_NONBLOCK) != 0)
        {
            ok = darwinEnableNonBlock(fds[i]);
        }
        if (!ok)
        {
            int error = errno;
            close(fds[0]);
            close(fds[1]);
            return -(int64)error;
        }
    }
    return 0;
}

// dup3 as dup2 followed by fcntl. Equal descriptors and unknown flags are
// EINVAL, as on Linux. The new descriptor gets FD_CLOEXEC only with O_CLOEXEC.
static int64 darwinDup3(int oldFd, int newFd, int flags)
{
    if (oldFd == newFd || (flags & ~O_CLOEXEC) != 0)
    {
        return -(int64)EINVAL;
    }
    if (dup2(oldFd, newFd) == -1)
    {
        return -(int64)errno;
    }
    if (!darwinSetCloseOnExec(newFd, (flags & O_CLOEXEC) != 0))
    {
        int error = errno;
        close(newFd);
        return -(int64)error;
    }
    return newFd;
}

// ppoll as poll. There is no signal mask argument (the wrapper passes NULL on
// Linux too), so nothing has to be swapped around the call. A timeout is
// rounded up to whole milliseconds, so a positive timeout never polls at once.
static int64 darwinPpoll(void* pollfds, uint64 count, const int64* timeoutNs)
{
    int timeoutMs = -1;
    if (timeoutNs != NULL)
    {
        if (*timeoutNs < 0)
        {
            return -(int64)EINVAL;
        }
        int64 ms = *timeoutNs / 1000000LL +
                   ((*timeoutNs % 1000000LL) != 0 ? 1 : 0);
        timeoutMs = (ms > INT_MAX) ? INT_MAX : (int)ms;
    }
    return posixResult(::poll((struct pollfd*)pollfds, (nfds_t)count,
                              timeoutMs));
}

// fdatasync: F_FULLFSYNC flushes the drive cache too; file systems that refuse
// it get a plain fsync.
static int64 darwinFdatasync(int fd)
{
    if (fcntl(fd, DARWIN_F_FULLFSYNC) != -1)
    {
        return 0;
    }
    return posixResult(::fsync(fd));
}

// fallocate for the modes 0, KEEP_SIZE and PUNCH_HOLE|KEEP_SIZE. Mode 0 preallocates the space past the current end of
// the file, then extends the file to offset+length; KEEP_SIZE preallocates the same space and leaves the size. Space
// inside the existing file is not preallocated. PUNCH_HOLE frees the range with F_PUNCHHOLE.
static int64 darwinFallocate(int fd, int mode, int64 offset, int64 length)
{
    const int64 maxOffset = 0x7fffffffffffffffLL;
    const bool keepSize = (mode & FALLOC_MODE_KEEP_SIZE) != 0;
    const bool punch = (mode & FALLOC_MODE_PUNCH_HOLE) != 0;
    if ((mode & ~(FALLOC_MODE_KEEP_SIZE | FALLOC_MODE_PUNCH_HOLE)) != 0 || (punch && !keepSize))
    {
        return -(int64)EOPNOTSUPP;
    }
    if (offset < 0 || length <= 0)
    {
        return -(int64)EINVAL;
    }
    if (length > maxOffset - offset)
    {
        return -(int64)EFBIG;
    }
    if (punch)
    {
        cDarwinPunchHole hole = { 0, 0, offset, length };
        if (fcntl(fd, DARWIN_F_PUNCHHOLE, &hole) == -1)
        {
            return -(int64)errno;
        }
        return 0;
    }
    struct stat st;
    if (fstat(fd, &st) != 0)
    {
        return -(int64)errno;
    }
    int64 end = offset + length;
    if ((int64)st.st_size >= end)
    {
        return 0;
    }

    // Contiguous blocks first; any pieces when the disk is too fragmented
    uint32 flags = DARWIN_F_ALLOCATECONTIG;
    int64 need = end - (int64)st.st_size;
    cDarwinFStore store = { flags, DARWIN_F_PEOFPOSMODE, 0, need, 0 };
    if (fcntl(fd, DARWIN_F_PREALLOCATE, &store) == -1)
    {
        flags = DARWIN_F_ALLOCATEALL;
        store.flags = flags;
        store.posMode = DARWIN_F_PEOFPOSMODE;
        store.offset = 0;
        store.length = need;
        store.bytesAllocated = 0;
        if (fcntl(fd, DARWIN_F_PREALLOCATE, &store) == -1)
        {
            return -(int64)errno;
        }
    }
    if (store.bytesAllocated < need)
    {
        return -(int64)ENOSPC;
    }
    if (!keepSize && ftruncate(fd, (off_t)end) != 0)
    {
        return -(int64)errno;
    }
    return 0;
}

// fadvise: only WILLNEED does anything (a read-ahead advisory). Other valid
// advice is accepted and ignored. A bad descriptor is EBADF for every advice.
static int64 darwinFadvise(int fd, int64 offset, int64 length, int advice)
{
    if (advice < POSIX_FADV_NORMAL || advice > POSIX_FADV_NOREUSE)
    {
        return -(int64)EINVAL;
    }
    if (offset < 0 || length < 0)
    {
        return -(int64)EINVAL;
    }
    if (fcntl(fd, F_GETFD) == -1)
    {
        return -(int64)errno;
    }
    if (advice != POSIX_FADV_WILLNEED)
    {
        return 0;
    }

    // A length of 0 means "to the end of the file"
    int64 count = length;
    if (count == 0)
    {
        struct stat st;
        if (fstat(fd, &st) != 0)
        {
            return -(int64)errno;
        }
        count = (int64)st.st_size - offset;
    }
    if (count <= 0)
    {
        return 0;
    }
    cDarwinRadvisory readAhead = { offset,
                                   (count > INT_MAX) ? INT_MAX : (int32)count };
    if (fcntl(fd, DARWIN_F_RDADVISE, &readAhead) == -1)
    {
        return -(int64)errno;
    }
    return 0;
}
#endif

int64 cPosixFile::read(int fd, void* buffer, uint64 length)
{
    return posixResult(::read(fd, buffer, (size_t)length));
}

int64 cPosixFile::write(int fd, const void* buffer, uint64 length)
{
    return posixResult(::write(fd, buffer, (size_t)length));
}

int64 cPosixFile::pread(int fd, void* buffer, uint64 length, int64 offset)
{
    return posixResult(::pread(fd, buffer, (size_t)length, (off_t)offset));
}

int64 cPosixFile::pwrite(int fd, const void* buffer, uint64 length,
                         int64 offset)
{
    return posixResult(::pwrite(fd, buffer, (size_t)length, (off_t)offset));
}

int64 cPosixFile::readv(int fd, const cPosixIoVec* iov, int count)
{
    struct iovec host[MAX_IOVECS];
    if (!toHostIovec(iov, count, host))
    {
        return -(int64)EINVAL;
    }
    return posixResult(::readv(fd, host, count));
}

int64 cPosixFile::writev(int fd, const cPosixIoVec* iov, int count)
{
    struct iovec host[MAX_IOVECS];
    if (!toHostIovec(iov, count, host))
    {
        return -(int64)EINVAL;
    }
    return posixResult(::writev(fd, host, count));
}

int64 cPosixFile::openAt(int dirfd, const char* path, int hostFlags,
                         uint32 mode)
{
    return posixResult(::openat(dirfd, path, hostFlags, (mode_t)mode));
}

int64 cPosixFile::createUnnamed(const char* directory, uint32 mode)
{
#if defined(__linux__) && defined(O_TMPFILE)
    int tmp = ::open(directory, O_TMPFILE | O_RDWR, (mode_t)mode);
    if (tmp >= 0)
    {
        return tmp;
    }
    // Some file systems (network and FUSE mounts) refuse O_TMPFILE: use the name route
    if (errno != EOPNOTSUPP && errno != EISDIR && errno != EINVAL)
    {
        return -(int64)errno;
    }
#endif
    // The name is only needed for the unlink that follows mkstemp(3) at once
    char name[1024];
    int len = snprintf(name, sizeof(name), "%s/xstlXXXXXX", directory);
    if (len < 0 || (size_t)len >= sizeof(name))
    {
        return -(int64)ENAMETOOLONG;
    }
    int fd = mkstemp(name);
    if (fd < 0)
    {
        return -(int64)errno;
    }
    if (::unlink(name) != 0 || ::fchmod(fd, (mode_t)mode) != 0)
    {
        int err = errno;
        ::close(fd);
        return -(int64)err;
    }
    return fd;
}

int64 cPosixFile::close(int fd)
{
    return posixResult(::close(fd));
}

int64 cPosixFile::lseek(int fd, int64 offset, int whence)
{
    return posixResult(::lseek(fd, (off_t)offset, whence));
}

int64 cPosixFile::dup(int fd)
{
    return posixResult(::dup(fd));
}

int64 cPosixFile::dup3(int oldFd, int newFd, int flags)
{
#if defined(__linux__)
    return posixResult(::dup3(oldFd, newFd, flags));
#elif defined(__APPLE__)
    return darwinDup3(oldFd, newFd, flags);
#else
    (void)oldFd; (void)newFd; (void)flags;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::pipe2(int fds[2], int flags)
{
#if defined(__linux__)
    return posixResult(::pipe2(fds, flags));
#elif defined(__APPLE__)
    return darwinPipe2(fds, flags);
#else
    (void)fds; (void)flags;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::eventfd(uint32 initval, int flags)
{
#ifdef __linux__
    return posixResult(::eventfd(initval, flags));
#else
    (void)initval; (void)flags;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::fcntlInt(int fd, int cmd, int64 arg)
{
    return posixResult(::fcntl(fd, cmd, (int)arg));
}

int64 cPosixFile::fcntlLock(int fd, int cmd, void* lockStruct)
{
    return posixResult(::fcntl(fd, cmd, (struct flock*)lockStruct));
}

int64 cPosixFile::ioctlBuffer(int fd, uint64 request, void* buffer)
{
    return posixResult(::ioctl(fd, (unsigned long)request, buffer));
}

int64 cPosixFile::ftruncate(int fd, int64 length)
{
    return posixResult(::ftruncate(fd, (off_t)length));
}

int64 cPosixFile::fsync(int fd)
{
    return posixResult(::fsync(fd));
}

int64 cPosixFile::fdatasync(int fd)
{
#if defined(__linux__)
    return posixResult(::fdatasync(fd));
#elif defined(__APPLE__)
    return darwinFdatasync(fd);
#else
    (void)fd;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::ppoll(void* pollfds, uint64 count, const int64* timeoutNs)
{
#ifdef __linux__
    struct timespec timeout;
    struct timespec* timeoutPtr = NULL;
    if (timeoutNs != NULL)
    {
        if (*timeoutNs < 0)
        {
            return -(int64)EINVAL;
        }
        timeout.tv_sec = (time_t)(*timeoutNs / 1000000000LL);
        timeout.tv_nsec = (long)(*timeoutNs % 1000000000LL);
        timeoutPtr = &timeout;
    }
    return posixResult(::ppoll((struct pollfd*)pollfds, (nfds_t)count,
                               timeoutPtr, NULL));
#elif defined(__APPLE__)
    return darwinPpoll(pollfds, count, timeoutNs);
#else
    (void)pollfds; (void)count; (void)timeoutNs;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::fdPath(int fd, char* buf, uint64 length)
{
#if defined(__linux__)
    char link[64];
    snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
    const ssize_t n = readlink(link, buf, length);
    if (n < 0)
    {
        return -(int64)errno;
    }
    if ((uint64)n >= length)
    {
        return -(int64)ENAMETOOLONG;
    }
    buf[n] = 0;
    return (int64)n;
#elif defined(__APPLE__)
    char path[PATH_MAX];
    if (fcntl(fd, DARWIN_F_GETPATH, path) == -1)
    {
        return -(int64)errno;
    }
    const uint64 count = strlen(path);
    if (count >= length)
    {
        return -(int64)ENAMETOOLONG;
    }
    memcpy(buf, path, count + 1);
    return (int64)count;
#else
    (void)fd; (void)buf; (void)length;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::fallocate(int fd, int mode, int64 offset, int64 length)
{
#if defined(__linux__)
    return posixResult(::fallocate(fd, mode, (off_t)offset, (off_t)length));
#elif defined(__APPLE__)
    return darwinFallocate(fd, mode, offset, length);
#else
    (void)fd; (void)mode; (void)offset; (void)length;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::fadvise(int fd, int64 offset, int64 length, int advice)
{
#if defined(__linux__)
    // posix_fadvise returns the error number itself, not -1 with errno
    int ret = posix_fadvise(fd, (off_t)offset, (off_t)length, advice);
    return (ret == 0) ? 0 : -(int64)ret;
#elif defined(__APPLE__)
    return darwinFadvise(fd, offset, length, advice);
#else
    (void)fd; (void)offset; (void)length; (void)advice;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::flock(int fd, int operation)
{
    return posixResult(::flock(fd, operation));
}

int64 cPosixFile::fchmod(int fd, uint32 mode)
{
#if defined(__linux__) || defined(__APPLE__)
    return posixResult(::fchmod(fd, (mode_t)mode));
#else
    (void)fd; (void)mode;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixFile::fchown(int fd, int64 uid, int64 gid)
{
#if defined(__linux__) || defined(__APPLE__)
    // -1 converts to (uid_t)-1 and (gid_t)-1, which chown() reads as "unchanged"
    return posixResult(::fchown(fd, (uid_t)uid, (gid_t)gid));
#else
    (void)fd; (void)uid; (void)gid;
    return -(int64)ENOSYS;
#endif
}
