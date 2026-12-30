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
 * unixPosixPath.cpp
 *
 * UNIX implementation of cPosixPath: thin wrappers over the *at() family and
 * getdents64/statx, returning 0 or >= 0 on success and -errno on failure.
 */

// System headers come before xStl/types.h ('uint' macro clash)
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <dirent.h>
#include <sys/mount.h>
#endif

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/os/posixPath.h"

// The interface carries the Linux AT_FDCWD (-100); other UNIX systems number it
// differently, so it is mapped to the host value there (identity on Linux)
static int hostDirFd(int64 dirfd)
{
    if (dirfd == -100)
    {
        return AT_FDCWD;
    }
    return (int)dirfd;
}

// The *at() flags also carry the Linux values (AT_SYMLINK_NOFOLLOW 0x100,
// AT_SYMLINK_FOLLOW 0x400, and 0x200 for AT_REMOVEDIR/AT_EACCESS). 'flag200'
// is the host flag that 0x200 stands for in the calling function (or 0).
static int hostAtFlags(int flags, int flag200)
{
#ifdef __linux__
    (void)flag200;
    return flags;
#else
    int host = 0;
    if (flags & 0x100) host |= AT_SYMLINK_NOFOLLOW;
    if (flags & 0x400) host |= AT_SYMLINK_FOLLOW;
    if (flags & 0x200) host |= flag200;
    return host;
#endif
}

// Converts a libc result (-1 with errno set) into the cPosixPath convention
static int64 posixResult(long ret)
{
    if (ret < 0)
    {
        return -(int64)errno;
    }
    return (int64)ret;
}

// The Linux value of AT_EMPTY_PATH. Darwin has no such flag: with it and an empty
// path, the *at() calls name the object that dirfd is (fstat, fchmod, fchown or
// futimens). AT_FDCWD names the working directory, which those calls reach through '.'.
#define XSTL_AT_EMPTY_PATH (0x1000)

static int emptyPathNamesDirFd(const char* path, int flags)
{
    return (flags & XSTL_AT_EMPTY_PATH) != 0 && path != NULL && path[0] == '\0';
}

// The Linux UTIME_NOW and UTIME_OMIT nanosecond values, and the Darwin values
// (UTIME_NOW -1 and UTIME_OMIT -2, from sys/stat.h). Linux hosts take them unchanged.
#define XSTL_UTIME_NOW ((1L << 30) - 1L)
#define XSTL_UTIME_OMIT ((1L << 30) - 2L)

static long hostUtimeNsec(int64 nsec)
{
#ifdef __APPLE__
    if (nsec == XSTL_UTIME_NOW) return -1;
    if (nsec == XSTL_UTIME_OMIT) return -2;
#endif
    return (long)nsec;
}

#ifdef __APPLE__

// The Linux struct statfs (64-bit layout, 120 bytes), the record statfs fills
struct cDarwinLinuxStatfs
{
    int64 type;
    int64 bsize;
    uint64 blocks;
    uint64 bfree;
    uint64 bavail;
    uint64 files;
    uint64 ffree;
    int32 fsid[2];
    int64 namelen;
    int64 frsize;
    int64 flags;
    int64 spare[4];
};
typedef char darwinStatfsSizeCheck[(sizeof(cDarwinLinuxStatfs) == 120) ? 1 : -1];

// Fills the Linux layout from a Darwin statfs. Darwin has no Linux file system
// magic (type is 0) and no name length field (255 is the Darwin NAME_MAX). The
// flags are mapped: MNT_RDONLY and MNT_NOSUID become ST_RDONLY (1) and ST_NOSUID (2).
static void darwinToLinuxStatfs(const struct statfs& host, void* buf)
{
    cDarwinLinuxStatfs out;
    memset(&out, 0, sizeof(out));
    out.bsize = (int64)host.f_bsize;
    out.blocks = (uint64)host.f_blocks;
    out.bfree = (uint64)host.f_bfree;
    out.bavail = (uint64)host.f_bavail;
    out.files = (uint64)host.f_files;
    out.ffree = (uint64)host.f_ffree;
    out.fsid[0] = host.f_fsid.val[0];
    out.fsid[1] = host.f_fsid.val[1];
    out.namelen = 255;
    out.frsize = (int64)host.f_bsize;
    if ((host.f_flags & MNT_RDONLY) != 0)
    {
        out.flags |= 1;
    }
    if ((host.f_flags & MNT_NOSUID) != 0)
    {
        out.flags |= 2;
    }
    memcpy(buf, &out, sizeof(out));
}

static int darwinFstatAt(int64 dirfd, const char* path, int flags, struct stat* st)
{
    if (!emptyPathNamesDirFd(path, flags))
    {
        return fstatat(hostDirFd(dirfd), path, st, hostAtFlags(flags, 0));
    }
    if (hostDirFd(dirfd) == AT_FDCWD)
    {
        return fstatat(AT_FDCWD, ".", st, 0);
    }
    return fstat((int)dirfd, st);
}

// The Linux struct statx (256 bytes), the record statx fills. Darwin fills the basic
// fields and the birth time from struct stat; the mount id and the direct I/O
// alignments are 0. A timestamp is { i64 tv_sec; u32 tv_nsec; i32 reserved }.
struct cDarwinStatxTime
{
    int64 sec;
    uint32 nsec;
    int32 reserved;
};

struct cDarwinStatx
{
    uint32 mask;
    uint32 blksize;
    uint64 attributes;
    uint32 nlink;
    uint32 uid;
    uint32 gid;
    uint16 mode;
    uint16 spare0;
    uint64 ino;
    uint64 size;
    uint64 blocks;
    uint64 attributesMask;
    cDarwinStatxTime atime;
    cDarwinStatxTime btime;
    cDarwinStatxTime ctime;
    cDarwinStatxTime mtime;
    uint32 rdevMajor;
    uint32 rdevMinor;
    uint32 devMajor;
    uint32 devMinor;
    uint64 mntId;
    uint32 dioMemAlign;
    uint32 dioOffsetAlign;
    uint64 spare3[12];
};
typedef char darwinStatxSizeCheck[(sizeof(cDarwinStatx) == 256) ? 1 : -1];

static void darwinStatxTime(cDarwinStatxTime& out, const struct timespec& ts)
{
    out.sec = (int64)ts.tv_sec;
    out.nsec = (uint32)ts.tv_nsec;
    out.reserved = 0;
}

// statx on Darwin: every basic field and the birth time are filled, so the mask
// reports STATX_BASIC_STATS (0x7ff) and STATX_BTIME (0x800) whatever was asked for.
static int64 darwinStatx(int64 dirfd, const char* path, int flags, void* buf)
{
    struct stat st;
    memset(&st, 0, sizeof(st));
    if (darwinFstatAt(dirfd, path, flags, &st) != 0)
    {
        return -(int64)errno;
    }
    cDarwinStatx out;
    memset(&out, 0, sizeof(out));
    out.mask = 0xfff;
    out.blksize = (uint32)st.st_blksize;
    out.nlink = (uint32)st.st_nlink;
    out.uid = (uint32)st.st_uid;
    out.gid = (uint32)st.st_gid;
    out.mode = (uint16)st.st_mode;
    out.ino = (uint64)st.st_ino;
    out.size = (uint64)st.st_size;
    out.blocks = (uint64)st.st_blocks;
    darwinStatxTime(out.atime, st.st_atimespec);
    darwinStatxTime(out.btime, st.st_birthtimespec);
    darwinStatxTime(out.ctime, st.st_ctimespec);
    darwinStatxTime(out.mtime, st.st_mtimespec);
    out.rdevMajor = (uint32)major(st.st_rdev);
    out.rdevMinor = (uint32)minor(st.st_rdev);
    out.devMajor = (uint32)major(st.st_dev);
    out.devMinor = (uint32)minor(st.st_dev);
    memcpy(buf, &out, sizeof(out));
    return 0;
}

// getdents64 on Darwin, producing the Linux linux_dirent64 records: u64 d_ino,
// i64 d_off, u16 d_reclen, u8 d_type, then the NUL terminated name, each record
// padded to 8 bytes. The telldir(3) values do not identify an entry on Darwin
// (they restart within one listing), so d_off is the 1-based index of the entry
// in the listing, which is the cookie of the entry after it, as on Linux. The
// file offset of fd holds the number of entries already returned (0 for a new
// directory): a later call reads the directory again and skips that many. This
// makes a listing read in pieces quadratic in the number of entries.
#define DARWIN_DIRENT64_NAME (19) // offsetof(linux_dirent64, d_name)

static int64 darwinGetdents64(int64 fd, void* buf, uint64 len)
{
    struct stat st;
    if (fstat((int)fd, &st) != 0)
    {
        return -(int64)errno;
    }
    if (!S_ISDIR(st.st_mode))
    {
        return -(int64)ENOTDIR;
    }
    off_t resume = lseek((int)fd, 0, SEEK_CUR);
    if (resume < 0)
    {
        return -(int64)errno;
    }

    // The stream reads through a duplicate, which shares the file offset
    int dupFd = dup((int)fd);
    if (dupFd < 0)
    {
        return -(int64)errno;
    }
    DIR* dir = fdopendir(dupFd);
    if (dir == NULL)
    {
        int error = errno;
        close(dupFd);
        return -(int64)error;
    }
    rewinddir(dir);

    // Skip the entries that earlier calls returned
    uint64 index = 0;
    while (index < (uint64)resume)
    {
        errno = 0;
        if (readdir(dir) == NULL)
        {
            int error = errno;
            closedir(dir);
            return -(int64)error;
        }
        index++;
    }

    unsigned char* out = static_cast<unsigned char*>(buf);
    uint64 used = 0;
    int readError = 0;
    for (;;)
    {
        errno = 0;
        struct dirent* entry = readdir(dir);
        if (entry == NULL)
        {
            readError = errno;
            break;
        }
        uint64 nameLength = strlen(entry->d_name);
        uint64 reclen = (DARWIN_DIRENT64_NAME + nameLength + 1 + 7) & ~(uint64)7;
        if (reclen > len - used)
        {
            // Nothing fits: the buffer is too small for the next record
            if (used == 0)
            {
                readError = EINVAL;
            }
            break;
        }
        uint64 ino = (uint64)entry->d_ino;
        int64 off = (int64)(index + 1);
        uint16 recordLength = (uint16)reclen;
        unsigned char* rec = out + used;
        memset(rec, 0, (size_t)reclen);
        memcpy(rec, &ino, sizeof(ino));
        memcpy(rec + 8, &off, sizeof(off));
        memcpy(rec + 16, &recordLength, sizeof(recordLength));
        rec[18] = entry->d_type;
        memcpy(rec + DARWIN_DIRENT64_NAME, entry->d_name, (size_t)nameLength + 1);
        used += reclen;
        index++;
    }
    if (readError != 0 && used == 0)
    {
        // The stream moved the shared offset: put it back, so a later call starts at the same entry
        lseek((int)fd, resume, SEEK_SET);
        closedir(dir);
        return -(int64)readError;
    }
    // index entries are now behind the descriptor, so the next call resumes there
    if (lseek((int)fd, (off_t)index, SEEK_SET) == (off_t)-1)
    {
        int error = errno;
        closedir(dir);
        return -(int64)error;
    }
    closedir(dir);
    return (int64)used;
}
#endif

int64 cPosixPath::fstatAt(int64 dirfd, const char* path, int flags,
                          cPosixStat& stat)
{
    struct stat st;
    memset(&st, 0, sizeof(st));
#ifdef __APPLE__
    int ret = darwinFstatAt(dirfd, path, flags, &st);
#else
    int ret = fstatat(hostDirFd(dirfd), path, &st, hostAtFlags(flags, 0));
#endif
    if (ret < 0)
    {
        return -(int64)errno;
    }
    stat.dev = (uint64)st.st_dev;
    stat.ino = (uint64)st.st_ino;
    stat.nlink = (uint64)st.st_nlink;
    stat.rdev = (uint64)st.st_rdev;
    stat.mode = (uint32)st.st_mode;
    stat.uid = (uint32)st.st_uid;
    stat.gid = (uint32)st.st_gid;
    stat.size = (int64)st.st_size;
    stat.blksize = (int64)st.st_blksize;
    stat.blocks = (int64)st.st_blocks;
#ifdef __APPLE__
    stat.atimeSec = (int64)st.st_atimespec.tv_sec;
    stat.atimeNsec = (int64)st.st_atimespec.tv_nsec;
    stat.mtimeSec = (int64)st.st_mtimespec.tv_sec;
    stat.mtimeNsec = (int64)st.st_mtimespec.tv_nsec;
    stat.ctimeSec = (int64)st.st_ctimespec.tv_sec;
    stat.ctimeNsec = (int64)st.st_ctimespec.tv_nsec;
#else
    stat.atimeSec = (int64)st.st_atim.tv_sec;
    stat.atimeNsec = (int64)st.st_atim.tv_nsec;
    stat.mtimeSec = (int64)st.st_mtim.tv_sec;
    stat.mtimeNsec = (int64)st.st_mtim.tv_nsec;
    stat.ctimeSec = (int64)st.st_ctim.tv_sec;
    stat.ctimeNsec = (int64)st.st_ctim.tv_nsec;
#endif
    return 0;
}

int64 cPosixPath::statx(int64 dirfd, const char* path, int flags, uint32 mask,
                        void* buf)
{
#ifdef __linux__
    // The raw call: no libc wrapper is needed, and buf is the kernel's struct
    return posixResult(syscall(SYS_statx, hostDirFd(dirfd), path, flags,
                               (unsigned int)mask, buf));
#elif defined(__APPLE__)
    (void)mask;
    return darwinStatx(dirfd, path, flags, buf);
#else
    (void)dirfd; (void)path; (void)flags; (void)mask; (void)buf;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixPath::faccessAt(int64 dirfd, const char* path, int mode, int flags)
{
    return posixResult(faccessat(hostDirFd(dirfd), path, mode, hostAtFlags(flags, AT_EACCESS)));
}

int64 cPosixPath::unlinkAt(int64 dirfd, const char* path, int flags)
{
    return posixResult(unlinkat(hostDirFd(dirfd), path, hostAtFlags(flags, AT_REMOVEDIR)));
}

int64 cPosixPath::makeFifo(const char* path, uint32 mode)
{
    return posixResult(::mkfifo(path, (mode_t)mode));
}

int64 cPosixPath::mkdirAt(int64 dirfd, const char* path, uint32 mode)
{
    return posixResult(mkdirat(hostDirFd(dirfd), path, (mode_t)mode));
}

int64 cPosixPath::renameAt2(int64 oldDirfd, const char* oldPath, int64 newDirfd,
                            const char* newPath, uint32 flags)
{
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 28))
    return posixResult(renameat2(hostDirFd(oldDirfd), oldPath, hostDirFd(newDirfd),
                                 newPath, (unsigned int)flags));
#elif defined(__linux__)
    return posixResult(syscall(SYS_renameat2, hostDirFd(oldDirfd), oldPath,
                               hostDirFd(newDirfd), newPath, (unsigned int)flags));
#elif defined(__APPLE__)
    // Darwin renameatx_np: RENAME_EXCL (0x4) refuses an existing target and
    // RENAME_SWAP (0x2) exchanges the two names. Other flag values are EINVAL.
    if (flags == 0)
    {
        return posixResult(renameat(hostDirFd(oldDirfd), oldPath, hostDirFd(newDirfd), newPath));
    }
    if (flags == 1)
    {
        return posixResult(renameatx_np(hostDirFd(oldDirfd), oldPath, hostDirFd(newDirfd),
                                        newPath, 0x4));
    }
    if (flags == 2)
    {
        return posixResult(renameatx_np(hostDirFd(oldDirfd), oldPath, hostDirFd(newDirfd),
                                        newPath, 0x2));
    }
    return -(int64)EINVAL;
#else
    (void)oldDirfd; (void)oldPath; (void)newDirfd; (void)newPath; (void)flags;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixPath::linkAt(int64 oldDirfd, const char* oldPath, int64 newDirfd,
                         const char* newPath, int flags)
{
    return posixResult(linkat(hostDirFd(oldDirfd), oldPath, hostDirFd(newDirfd), newPath,
                              hostAtFlags(flags, 0)));
}

int64 cPosixPath::symlinkAt(const char* target, int64 newDirfd,
                            const char* linkPath)
{
    return posixResult(symlinkat(target, hostDirFd(newDirfd), linkPath));
}

int64 cPosixPath::readlinkAt(int64 dirfd, const char* path, char* buf,
                             uint64 len)
{
    return posixResult((long)readlinkat(hostDirFd(dirfd), path, buf, (size_t)len));
}

int64 cPosixPath::getcwd(char* buf, uint64 len)
{
    // getcwd(NULL, 0) would allocate; callers always pass their own buffer
    if (buf == NULL || len == 0)
    {
        return -(int64)EINVAL;
    }
    if (::getcwd(buf, (size_t)len) == NULL)
    {
        return -(int64)errno;
    }
    return (int64)strlen(buf) + 1;
}

int64 cPosixPath::chdir(const char* path)
{
    return posixResult(::chdir(path));
}

int64 cPosixPath::fchdir(int64 fd)
{
    return posixResult(::fchdir((int)fd));
}

int64 cPosixPath::umask(uint32 mask)
{
    return (int64)::umask((mode_t)mask);
}

int64 cPosixPath::utimensAt(int64 dirfd, const char* path, const int64* times,
                            int flags)
{
    struct timespec ts[2];
    struct timespec* request = NULL;
    if (times != NULL)
    {
        ts[0].tv_sec = (time_t)times[0];
        ts[0].tv_nsec = hostUtimeNsec(times[1]);
        ts[1].tv_sec = (time_t)times[2];
        ts[1].tv_nsec = hostUtimeNsec(times[3]);
        request = ts;
    }
    if (emptyPathNamesDirFd(path, flags))
    {
        int ret = (hostDirFd(dirfd) == AT_FDCWD) ? utimensat(AT_FDCWD, ".", request, 0)
                                                 : futimens((int)dirfd, request);
        return posixResult(ret);
    }
    return posixResult(utimensat(hostDirFd(dirfd), path, request, hostAtFlags(flags, 0)));
}

int64 cPosixPath::fchmodAt(int64 dirfd, const char* path, uint32 mode, int flags)
{
    // Every host takes the empty-path form here: glibc's fchmodat refuses AT_EMPTY_PATH
    if (emptyPathNamesDirFd(path, flags))
    {
        int ret = (hostDirFd(dirfd) == AT_FDCWD) ? fchmodat(AT_FDCWD, ".", (mode_t)mode, 0)
                                                 : fchmod((int)dirfd, (mode_t)mode);
        return posixResult(ret);
    }
    return posixResult(fchmodat(hostDirFd(dirfd), path, (mode_t)mode, hostAtFlags(flags, 0)));
}

int64 cPosixPath::fchownAt(int64 dirfd, const char* path, int64 uid, int64 gid,
                           int flags)
{
#ifdef __linux__
    // -1 converts to (uid_t)-1 and (gid_t)-1, which the kernel reads as "unchanged"
    return posixResult(fchownat(hostDirFd(dirfd), path, (uid_t)uid, (gid_t)gid, flags));
#elif defined(__APPLE__)
    // -1 converts to (uid_t)-1 and (gid_t)-1, as on Linux
    if (emptyPathNamesDirFd(path, flags))
    {
        int ret = (hostDirFd(dirfd) == AT_FDCWD)
                      ? fchownat(AT_FDCWD, ".", (uid_t)uid, (gid_t)gid, 0)
                      : fchown((int)dirfd, (uid_t)uid, (gid_t)gid);
        return posixResult(ret);
    }
    return posixResult(fchownat(hostDirFd(dirfd), path, (uid_t)uid, (gid_t)gid,
                                hostAtFlags(flags, 0)));
#else
    (void)dirfd; (void)path; (void)uid; (void)gid; (void)flags;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixPath::getdents64(int64 fd, void* buf, uint64 len)
{
    // Raw call: glibc only gained a wrapper in 2.30 and the records are the kernel's
#ifdef __linux__
    return posixResult(syscall(SYS_getdents64, (int)fd, buf, (size_t)len));
#elif defined(__APPLE__)
    return darwinGetdents64(fd, buf, len);
#else
    (void)fd; (void)buf; (void)len;
    return -(int64)ENOSYS;
#endif
}

// readDirectory: the whole listing in one call, from the first entry. Linux reads the getdents64 records; Darwin
// reads readdir(3) from a duplicate, which shares the file offset of fd. On an error the list keeps what was read.
int64 cPosixPath::readDirectory(int64 fd, cList<cPosixDirEntry>& list)
{
#if defined(__linux__)
    if (lseek((int)fd, 0, SEEK_SET) < 0)
    {
        return -(int64)errno;
    }
    uint8 buf[32768];
    for (;;)
    {
        const int64 got = getdents64(fd, buf, sizeof(buf));
        if (got <= 0)
        {
            return got;
        }
        // struct linux_dirent64: u64 d_ino, i64 d_off, u16 d_reclen, u8 d_type, then the name
        uint64 off = 0;
        while (off < (uint64)got)
        {
            uint64 ino = 0;
            uint16 reclen = 0;
            memcpy(&ino, buf + off, sizeof(ino));
            memcpy(&reclen, buf + off + 16, sizeof(reclen));
            if (reclen < 20 || off + reclen > (uint64)got || buf[off + reclen - 1] != 0)
            {
                return -(int64)EIO;
            }
            cPosixDirEntry entry;
            entry.ino = ino;
            entry.type = buf[off + 18];
            entry.name = cNString(reinterpret_cast<const char*>(buf + off + 19));
            list.append(entry);
            off += reclen;
        }
    }
#elif defined(__APPLE__)
    const int dupFd = dup((int)fd);
    if (dupFd < 0)
    {
        return -(int64)errno;
    }
    DIR* dir = fdopendir(dupFd);
    if (dir == NULL)
    {
        const int error = errno;
        close(dupFd);
        return -(int64)error;
    }
    rewinddir(dir);
    for (;;)
    {
        errno = 0;
        const struct dirent* entry = readdir(dir);
        if (entry == NULL)
        {
            const int error = errno;
            closedir(dir);
            return -(int64)error;
        }
        cPosixDirEntry item;
        item.ino = (uint64)entry->d_ino;
        item.type = entry->d_type;
        item.name = cNString(entry->d_name);
        list.append(item);
    }
#else
    (void)fd; (void)list;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixPath::statfs(const char* path, void* buf)
{
    // The raw call: the kernel's struct statfs is the Linux layout (120 bytes)
#ifdef __linux__
    return posixResult(syscall(SYS_statfs, path, buf));
#elif defined(__APPLE__)
    struct statfs host;
    if (::statfs(path, &host) != 0)
    {
        return -(int64)errno;
    }
    darwinToLinuxStatfs(host, buf);
    return 0;
#else
    (void)path; (void)buf;
    return -(int64)ENOSYS;
#endif
}

int64 cPosixPath::fstatfs(int64 fd, void* buf)
{
#ifdef __linux__
    return posixResult(syscall(SYS_fstatfs, (int)fd, buf));
#elif defined(__APPLE__)
    struct statfs host;
    if (::fstatfs((int)fd, &host) != 0)
    {
        return -(int64)errno;
    }
    darwinToLinuxStatfs(host, buf);
    return 0;
#else
    (void)fd; (void)buf;
    return -(int64)ENOSYS;
#endif
}
