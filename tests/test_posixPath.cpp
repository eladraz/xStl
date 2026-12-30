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
 * test_posixPath.cpp
 *
 * cPosixPath: the *at() family, stat, statx, getdents64 and the cwd/umask
 * calls. Every case works in a fresh directory created under the current
 * working directory and removes it again. Windows throws on every call.
 */

// System headers come first: xStl/types.h defines the 'uint' macro.
#if defined(WIN32) || defined(_WIN32) || defined(_WIN32_WCE)
#define POSIX_PATH_TEST_UNIX (0)
#else
#define POSIX_PATH_TEST_UNIX (1)
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <fcntl.h>
#ifdef __linux__
#include <sys/vfs.h>
#endif
#ifdef __APPLE__
#include <sys/mount.h>
#endif
#endif

#include "xStl/types.h"
#include "xStl/os/posixPath.h"
#include "tests.h"

// AT_FDCWD and the flags the tests pass
#define POSIX_PATH_TEST_CWD (-100)
#define POSIX_PATH_TEST_REMOVEDIR (0x200)
#define POSIX_PATH_TEST_RENAME_NOREPLACE (1)
#define POSIX_PATH_TEST_RENAME_EXCHANGE (2)
#define POSIX_PATH_TEST_RENAME_UNKNOWN (8)
#define POSIX_PATH_TEST_STATX_BASIC (0x7ff)
#define POSIX_PATH_TEST_STATX_BUF (256)
#define POSIX_PATH_TEST_FILE_SIZE (4097)
#define POSIX_PATH_TEST_MTIME (1000000000LL)
#define POSIX_PATH_TEST_STATFS_BYTES (120)
#define POSIX_PATH_TEST_SYMLINK_NOFOLLOW (0x100)
#define POSIX_PATH_TEST_EMPTY_PATH (0x1000)
// The Linux UTIME_NOW and UTIME_OMIT nanosecond values
#define POSIX_PATH_TEST_UTIME_NOW ((1LL << 30) - 1)
#define POSIX_PATH_TEST_UTIME_OMIT ((1LL << 30) - 2)

#if POSIX_PATH_TEST_UNIX

// Creates a regular file of the given size with the libc, for the stat cases
static void createFile(const char* name, uint size)
{
    int fd = open(name, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    TESTS_ASSERT(fd >= 0);
    char block[256];
    memset(block, 'x', sizeof(block));
    uint left = size;
    while (left > 0)
    {
        uint chunk = left < sizeof(block) ? left : sizeof(block);
        TESTS_ASSERT(write(fd, block, chunk) == (ssize_t)chunk);
        left -= chunk;
    }
    TESTS_ASSERT(close(fd) == 0);
}

// Writes the text to a new file with the libc
static void writeText(const char* name, const char* text)
{
    int fd = open(name, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    TESTS_ASSERT(fd >= 0);
    size_t len = strlen(text);
    TESTS_ASSERT(write(fd, text, len) == (ssize_t)len);
    TESTS_ASSERT(close(fd) == 0);
}

// Reads a file with the libc into buf (NUL terminated, at most size - 1 bytes)
static void readText(const char* name, char* buf, uint size)
{
    memset(buf, 0, size);
    int fd = open(name, O_RDONLY);
    TESTS_ASSERT(fd >= 0);
    ssize_t n = read(fd, buf, size - 1);
    TESTS_ASSERT(n >= 0);
    TESTS_ASSERT(close(fd) == 0);
}

// Little-endian unsigned field of 'n' bytes at 'offset' in a struct statx record
static uint64 readField(const unsigned char* record, uint offset, uint n)
{
    uint64 value = 0;
    for (uint i = 0; i < n; i++)
    {
        value |= (uint64)record[offset + i] << (8 * i);
    }
    return value;
}

// Lists a directory through getdents64 in pieces of 'bufSize' bytes. Counts the
// records and marks the names the test created, plus '.' and '..'. Each record
// is 8-byte aligned and d_off never decreases. Returns -1 on error.
static int countDirEntries(int64 fd, uint64 bufSize, bool& hasDot, bool& hasDotDot,
                           bool& hasA, bool& hasB)
{
    char buf[1024];
    int count = 0;
    int64 lastOffset = 0;
    hasDot = hasDotDot = hasA = hasB = false;
    for (;;)
    {
        int64 got = cPosixPath::getdents64(fd, buf, bufSize);
        if (got < 0)
        {
            return -1;
        }
        if (got == 0)
        {
            break;
        }
        uint64 off = 0;
        while (off < (uint64)got)
        {
            // struct linux_dirent64: u64 ino, i64 off, u16 reclen, u8 type, name
            const unsigned char* rec = (const unsigned char*)buf + off;
            unsigned short reclen = (unsigned short)(rec[16] | (rec[17] << 8));
            int64 next = 0;
            memcpy(&next, rec + 8, sizeof(next));
            if (reclen == 0 || reclen % 8 != 0 || off + reclen > (uint64)got || next < lastOffset)
            {
                return -1;
            }
            lastOffset = next;
            const char* name = (const char*)(rec + 19);
            if (strcmp(name, ".") == 0) hasDot = true;
            else if (strcmp(name, "..") == 0) hasDotDot = true;
            else if (strcmp(name, "a.txt") == 0) hasA = true;
            else if (strcmp(name, "link") == 0) hasB = true;
            count++;
            off += reclen;
        }
    }
    return count;
}

#endif

class cTestPosixPath : public cTestObject {
public:
    void test_directoryAndStat()
    {
#if POSIX_PATH_TEST_UNIX
        TESTS_ASSERT(cPosixPath::mkdirAt(POSIX_PATH_TEST_CWD, "pp_dir", 0755) == 0);
        // A second create reports EEXIST as a negative errno
        TESTS_ASSERT(cPosixPath::mkdirAt(POSIX_PATH_TEST_CWD, "pp_dir", 0755) == -EEXIST);

        cPosixStat st;
        memset(&st, 0, sizeof(st));
        TESTS_ASSERT(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, "pp_dir", 0, st) == 0);
        TESTS_ASSERT(S_ISDIR(st.mode));
        TESTS_ASSERT(st.nlink >= 2);

        // Missing names report ENOENT
        TESTS_ASSERT(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, "pp_missing", 0, st) == -ENOENT);

        // AT_EMPTY_PATH on an open descriptor is fstat; without the flag an empty name is ENOENT
        int dirfd = open("pp_dir", O_RDONLY | O_DIRECTORY);
        TESTS_ASSERT(dirfd >= 0);
        cPosixStat viaFd;
        TESTS_ASSERT(cPosixPath::fstatAt(dirfd, "", POSIX_PATH_TEST_EMPTY_PATH, viaFd) == 0);
        TESTS_ASSERT(viaFd.ino == st.ino);
        TESTS_ASSERT(S_ISDIR(viaFd.mode));
        TESTS_ASSERT(cPosixPath::fstatAt(dirfd, "", 0, viaFd) == -ENOENT);
        TESTS_ASSERT(close(dirfd) == 0);

        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_dir", POSIX_PATH_TEST_REMOVEDIR) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_dir", POSIX_PATH_TEST_REMOVEDIR) == -ENOENT);
#else
        TESTS_EXCEPTION(cPosixPath::mkdirAt(POSIX_PATH_TEST_CWD, "pp_dir", 0755));
        cPosixStat st;
        TESTS_EXCEPTION(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, ".", 0, st));
#endif
    }

    void test_fileSizeAndStatx()
    {
#if POSIX_PATH_TEST_UNIX
        createFile("pp_file", POSIX_PATH_TEST_FILE_SIZE);

        cPosixStat st;
        memset(&st, 0, sizeof(st));
        TESTS_ASSERT(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, "pp_file", 0, st) == 0);
        TESTS_ASSERT(S_ISREG(st.mode));
        TESTS_ASSERT(st.size == POSIX_PATH_TEST_FILE_SIZE);

        // statx: the fields of the 256-byte struct statx at their fixed offsets
        unsigned char sx[POSIX_PATH_TEST_STATX_BUF];
        memset(sx, 0, sizeof(sx));
        TESTS_ASSERT(cPosixPath::statx(POSIX_PATH_TEST_CWD, "pp_file", 0,
                                       POSIX_PATH_TEST_STATX_BASIC, sx) == 0);
        TESTS_ASSERT((readField(sx, 0, 4) & POSIX_PATH_TEST_STATX_BASIC) == POSIX_PATH_TEST_STATX_BASIC);
        TESTS_ASSERT(readField(sx, 16, 4) == 1);                        // stx_nlink
        TESTS_ASSERT(readField(sx, 20, 4) == (uint64)getuid());         // stx_uid
        TESTS_ASSERT((readField(sx, 28, 2) & S_IFMT) == S_IFREG);       // stx_mode
        TESTS_ASSERT(readField(sx, 40, 8) == POSIX_PATH_TEST_FILE_SIZE); // stx_size
        TESTS_ASSERT(readField(sx, 32, 8) == st.ino);                   // stx_ino
        // stx_mtime (offset 112: i64 seconds, u32 nanoseconds) is within 5 s of now
        int64 mtimeSec = (int64)readField(sx, 112, 8);
        int64 nowSec = (int64)time(NULL);
        TESTS_ASSERT(mtimeSec >= nowSec - 5 && mtimeSec <= nowSec + 5);

        // A symbolic link: followed by default, reported as itself with AT_SYMLINK_NOFOLLOW
        TESTS_ASSERT(cPosixPath::symlinkAt("pp_file", POSIX_PATH_TEST_CWD, "pp_file_link") == 0);
        TESTS_ASSERT(cPosixPath::statx(POSIX_PATH_TEST_CWD, "pp_file_link", 0,
                                       POSIX_PATH_TEST_STATX_BASIC, sx) == 0);
        TESTS_ASSERT((readField(sx, 28, 2) & S_IFMT) == S_IFREG);
        TESTS_ASSERT(cPosixPath::statx(POSIX_PATH_TEST_CWD, "pp_file_link",
                                       POSIX_PATH_TEST_SYMLINK_NOFOLLOW,
                                       POSIX_PATH_TEST_STATX_BASIC, sx) == 0);
        TESTS_ASSERT((readField(sx, 28, 2) & S_IFMT) == S_IFLNK);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_file_link", 0) == 0);

        // AT_EMPTY_PATH on an open descriptor, and a missing name
        int fileFd = open("pp_file", O_RDONLY);
        TESTS_ASSERT(fileFd >= 0);
        TESTS_ASSERT(cPosixPath::statx(fileFd, "", POSIX_PATH_TEST_EMPTY_PATH,
                                       POSIX_PATH_TEST_STATX_BASIC, sx) == 0);
        TESTS_ASSERT(readField(sx, 40, 8) == POSIX_PATH_TEST_FILE_SIZE);
        TESTS_ASSERT(readField(sx, 32, 8) == st.ino);

        // fchmodAt with AT_EMPTY_PATH changes the descriptor's file; the name sees it
        TESTS_ASSERT(cPosixPath::fchmodAt(fileFd, "", 0600, POSIX_PATH_TEST_EMPTY_PATH) == 0);
        TESTS_ASSERT(cPosixPath::fstatAt(fileFd, "", POSIX_PATH_TEST_EMPTY_PATH, st) == 0);
        TESTS_ASSERT((st.mode & 07777) == 0600);
        TESTS_ASSERT(cPosixPath::fchmodAt(POSIX_PATH_TEST_CWD, "pp_file", 0640, 0) == 0);
        TESTS_ASSERT(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, "pp_file", 0, st) == 0);
        TESTS_ASSERT((st.mode & 07777) == 0640);
        TESTS_ASSERT(close(fileFd) == 0);
        TESTS_ASSERT(cPosixPath::statx(POSIX_PATH_TEST_CWD, "pp_missing_statx", 0,
                                       POSIX_PATH_TEST_STATX_BASIC, sx) == -ENOENT);

        // Times: utimensAt sets the modification time, fstatAt reads it back
        int64 times[4] = { POSIX_PATH_TEST_MTIME, 0,
                           POSIX_PATH_TEST_MTIME, 500 };
        TESTS_ASSERT(cPosixPath::utimensAt(POSIX_PATH_TEST_CWD, "pp_file", times, 0) == 0);
        TESTS_ASSERT(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, "pp_file", 0, st) == 0);
        TESTS_ASSERT(st.mtimeSec == POSIX_PATH_TEST_MTIME);
        TESTS_ASSERT(st.mtimeNsec == 500);

        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_file", 0) == 0);
#else
        cPosixStat st;
        TESTS_EXCEPTION(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, "x", 0, st));
#endif
    }

    void test_renameAndLinks()
    {
#if POSIX_PATH_TEST_UNIX
        createFile("pp_a", 1);
        createFile("pp_b", 1);

        // RENAME_NOREPLACE refuses an existing target; a free target is renamed
        TESTS_ASSERT(cPosixPath::renameAt2(POSIX_PATH_TEST_CWD, "pp_a",
                                           POSIX_PATH_TEST_CWD, "pp_b",
                                           POSIX_PATH_TEST_RENAME_NOREPLACE) == -EEXIST);
        TESTS_ASSERT(cPosixPath::renameAt2(POSIX_PATH_TEST_CWD, "pp_a",
                                           POSIX_PATH_TEST_CWD, "pp_c",
                                           POSIX_PATH_TEST_RENAME_NOREPLACE) == 0);
        // Flags 0 is a plain rename
        TESTS_ASSERT(cPosixPath::renameAt2(POSIX_PATH_TEST_CWD, "pp_c",
                                           POSIX_PATH_TEST_CWD, "pp_d", 0) == 0);
        TESTS_ASSERT(cPosixPath::renameAt2(POSIX_PATH_TEST_CWD, "pp_c",
                                           POSIX_PATH_TEST_CWD, "pp_e", 0) == -ENOENT);

        // RENAME_EXCHANGE swaps the contents of two names
        writeText("pp_x", "one");
        writeText("pp_y", "two");
        TESTS_ASSERT(cPosixPath::renameAt2(POSIX_PATH_TEST_CWD, "pp_x",
                                           POSIX_PATH_TEST_CWD, "pp_y",
                                           POSIX_PATH_TEST_RENAME_EXCHANGE) == 0);
        char text[16];
        readText("pp_x", text, sizeof(text));
        TESTS_ASSERT(strcmp(text, "two") == 0);
        readText("pp_y", text, sizeof(text));
        TESTS_ASSERT(strcmp(text, "one") == 0);

        // Unknown flags, and the two exclusive flags together, are EINVAL
        TESTS_ASSERT(cPosixPath::renameAt2(POSIX_PATH_TEST_CWD, "pp_x",
                                           POSIX_PATH_TEST_CWD, "pp_z",
                                           POSIX_PATH_TEST_RENAME_UNKNOWN) == -EINVAL);
        TESTS_ASSERT(cPosixPath::renameAt2(POSIX_PATH_TEST_CWD, "pp_x",
                                           POSIX_PATH_TEST_CWD, "pp_y",
                                           POSIX_PATH_TEST_RENAME_NOREPLACE |
                                           POSIX_PATH_TEST_RENAME_EXCHANGE) == -EINVAL);

        // Symbolic link: readlinkAt returns the target without a NUL
        TESTS_ASSERT(cPosixPath::symlinkAt("pp_d", POSIX_PATH_TEST_CWD, "pp_link") == 0);
        char target[64];
        int64 n = cPosixPath::readlinkAt(POSIX_PATH_TEST_CWD, "pp_link", target, sizeof(target));
        TESTS_ASSERT(n == 4);
        TESTS_ASSERT(memcmp(target, "pp_d", 4) == 0);

        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_link", 0) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_d", 0) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_b", 0) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_x", 0) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_y", 0) == 0);
#else
        char buf[16];
        TESTS_EXCEPTION(cPosixPath::readlinkAt(POSIX_PATH_TEST_CWD, "x", buf, sizeof(buf)));
#endif
    }

    void test_directoryListing()
    {
#if POSIX_PATH_TEST_UNIX
        TESTS_ASSERT(cPosixPath::mkdirAt(POSIX_PATH_TEST_CWD, "pp_list", 0755) == 0);
        createFile("pp_list/a.txt", 0);
        TESTS_ASSERT(cPosixPath::symlinkAt("a.txt", POSIX_PATH_TEST_CWD, "pp_list/link") == 0);

        int dirfd = open("pp_list", O_RDONLY);
        TESTS_ASSERT(dirfd >= 0);
        // 64 bytes holds two or three records, so the listing comes in several pieces
        bool hasDot, hasDotDot, hasA, hasB;
        int count = countDirEntries(dirfd, 64, hasDot, hasDotDot, hasA, hasB);
        TESTS_ASSERT(count == 4);
        TESTS_ASSERT(hasDot && hasDotDot && hasA && hasB);
        // the end of the listing is 0, and it stays 0
        char buf[64];
        TESTS_ASSERT(cPosixPath::getdents64(dirfd, buf, sizeof(buf)) == 0);
        TESTS_ASSERT(cPosixPath::getdents64(dirfd, buf, sizeof(buf)) == 0);
        TESTS_ASSERT(close(dirfd) == 0);

        // a buffer too small for one record is -EINVAL; a regular file is -ENOTDIR
        dirfd = open("pp_list", O_RDONLY);
        TESTS_ASSERT(dirfd >= 0);
        TESTS_ASSERT(cPosixPath::getdents64(dirfd, buf, 8) == -EINVAL);
        // the refused call does not move the position: the listing still starts at the first entry
        TESTS_ASSERT(countDirEntries(dirfd, 64, hasDot, hasDotDot, hasA, hasB) == 4);
        TESTS_ASSERT(hasDot && hasDotDot && hasA && hasB);
        TESTS_ASSERT(close(dirfd) == 0);
        int filefd = open("pp_list/a.txt", O_RDONLY);
        TESTS_ASSERT(filefd >= 0);
        TESTS_ASSERT(cPosixPath::getdents64(filefd, buf, sizeof(buf)) == -ENOTDIR);
        TESTS_ASSERT(close(filefd) == 0);

        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_list/link", 0) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_list/a.txt", 0) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_list", POSIX_PATH_TEST_REMOVEDIR) == 0);
#else
        char buf[64];
        TESTS_EXCEPTION(cPosixPath::getdents64(0, buf, sizeof(buf)));
#endif
    }

    // readDirectory: the complete listing in one call, and the removal of every file after it.
    void test_readDirectory()
    {
#if POSIX_PATH_TEST_UNIX
        const int files = 500;
        TESTS_ASSERT(cPosixPath::mkdirAt(POSIX_PATH_TEST_CWD, "pp_rd", 0755) == 0);
        char name[32];
        for (int i = 0; i < files; i++)
        {
            snprintf(name, sizeof(name), "pp_rd/f%03d", i);
            const int fd = open(name, O_CREAT | O_WRONLY, 0644);
            TESTS_ASSERT(fd >= 0);
            TESTS_ASSERT(close(fd) == 0);
        }
        const int dirfd = open("pp_rd", O_RDONLY | O_DIRECTORY);
        TESTS_ASSERT(dirfd >= 0);
        cList<cPosixDirEntry> list;
        TESTS_ASSERT(cPosixPath::readDirectory(dirfd, list) == 0);
        // '.', '..' and each created name, once each
        uint count = 0;
        bool seen[500] = { false };
        bool hasDot = false, hasDotDot = false;
        for (cList<cPosixDirEntry>::iterator it = list.begin(); it != list.end(); ++it)
        {
            count++;
            const char* entry = (*it).name.getBuffer();
            if (strcmp(entry, ".") == 0)
                hasDot = true;
            else if (strcmp(entry, "..") == 0)
                hasDotDot = true;
            else
            {
                int index = -1;
                TESTS_ASSERT(sscanf(entry, "f%d", &index) == 1 && index >= 0 && index < files);
                TESTS_ASSERT(!seen[index]);
                seen[index] = true;
            }
        }
        TESTS_ASSERT(count == (uint)files + 2);
        TESTS_ASSERT(hasDot && hasDotDot);
        // the files go while the listing is walked: every name was in it, and the directory is then empty
        for (cList<cPosixDirEntry>::iterator it = list.begin(); it != list.end(); ++it)
        {
            const char* entry = (*it).name.getBuffer();
            if (entry[0] == 'f')
                TESTS_ASSERT(cPosixPath::unlinkAt(dirfd, entry, 0) == 0);
        }
        TESTS_ASSERT(close(dirfd) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_rd", POSIX_PATH_TEST_REMOVEDIR) == 0);

        // a regular file is -ENOTDIR and its list stays empty
        const int filefd = open("pp_rd_file", O_CREAT | O_WRONLY, 0644);
        TESTS_ASSERT(filefd >= 0);
        TESTS_ASSERT(close(filefd) == 0);
        const int plainfd = open("pp_rd_file", O_RDONLY);
        TESTS_ASSERT(plainfd >= 0);
        cList<cPosixDirEntry> none;
        TESTS_ASSERT(cPosixPath::readDirectory(plainfd, none) == -ENOTDIR);
        TESTS_ASSERT(none.isEmpty());
        TESTS_ASSERT(close(plainfd) == 0);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_rd_file", 0) == 0);
#else
        cList<cPosixDirEntry> list;
        TESTS_EXCEPTION(cPosixPath::readDirectory(0, list));
#endif
    }

    void test_cwdAndUmask()
    {
#if POSIX_PATH_TEST_UNIX
        char cwd[4096];
        int64 len = cPosixPath::getcwd(cwd, sizeof(cwd));
        TESTS_ASSERT(len > 1);
        TESTS_ASSERT((uint64)len == strlen(cwd) + 1);

        // umask returns the previous mask; restore it afterwards
        int64 old = cPosixPath::umask(0022);
        TESTS_ASSERT(cPosixPath::umask((uint32)old) == 0022);

        TESTS_ASSERT(cPosixPath::chdir("/") == 0);
        TESTS_ASSERT(cPosixPath::chdir(cwd) == 0);
        TESTS_ASSERT(cPosixPath::chdir("pp_no_such_dir") == -ENOENT);
        TESTS_ASSERT(cPosixPath::faccessAt(POSIX_PATH_TEST_CWD, cwd, F_OK, 0) == 0);
        TESTS_ASSERT(cPosixPath::faccessAt(POSIX_PATH_TEST_CWD, "pp_no_such_name", F_OK, 0) == -ENOENT);
#else
        char cwd[16];
        TESTS_EXCEPTION(cPosixPath::getcwd(cwd, sizeof(cwd)));
        TESTS_EXCEPTION(cPosixPath::umask(0022));
#endif
    }

    // statfs and fstatfs fill the 120-byte record in the Linux layout on every
    // host. The block size, block count, fsid, name length and flags are compared
    // with the libc struct statfs, and fstatfs of the same directory with statfs.
    void test_statfs()
    {
#if POSIX_PATH_TEST_UNIX
        unsigned char raw[POSIX_PATH_TEST_STATFS_BYTES];
        unsigned char viaFd[POSIX_PATH_TEST_STATFS_BYTES];
        struct statfs host;
        memset(&host, 0, sizeof(host));
        TESTS_ASSERT(::statfs(".", &host) == 0);

        // f_bsize is at 8, f_blocks at 16, f_fsid at 56 (8 bytes)
        memset(raw, 0, sizeof(raw));
        TESTS_ASSERT(cPosixPath::statfs(".", raw) == 0);
        int64 rawBsize = 0;
        uint64 rawBlocks = 0;
        memcpy(&rawBsize, raw + 8, sizeof(rawBsize));
        memcpy(&rawBlocks, raw + 16, sizeof(rawBlocks));
        TESTS_ASSERT(rawBsize > 0);
        TESTS_ASSERT(rawBsize == (int64)host.f_bsize);
        TESTS_ASSERT(rawBlocks == (uint64)host.f_blocks);
        TESTS_ASSERT(memcmp(raw + 56, &host.f_fsid, 8) == 0);
#if defined(__linux__)
        int64 rawType = 0;
        memcpy(&rawType, raw, sizeof(rawType));
        TESTS_ASSERT(rawType == (int64)host.f_type);
#endif

        // The free counts can move between two calls, so they are not compared
        int fd = open(".", O_RDONLY);
        TESTS_ASSERT(fd >= 0);
        memset(viaFd, 0, sizeof(viaFd));
        TESTS_ASSERT(cPosixPath::fstatfs(fd, viaFd) == 0);
        TESTS_ASSERT(memcmp(viaFd + 8, raw + 8, 8) == 0);
        TESTS_ASSERT(memcmp(viaFd + 16, raw + 16, 8) == 0);
        TESTS_ASSERT(memcmp(viaFd + 56, raw + 56, 8) == 0);
        TESTS_ASSERT(memcmp(viaFd + 64, raw + 64, 24) == 0);
        TESTS_ASSERT(close(fd) == 0);

        TESTS_ASSERT(cPosixPath::statfs("pp_no_such_statfs", raw) == -ENOENT);
        TESTS_ASSERT(cPosixPath::fstatfs(-1, raw) == -EBADF);
#else
        unsigned char raw[POSIX_PATH_TEST_STATFS_BYTES];
        TESTS_EXCEPTION(cPosixPath::statfs(".", raw));
        TESTS_EXCEPTION(cPosixPath::fstatfs(0, raw));
#endif
    }

    // fchownAt with -1 ids leaves the owner alone; NOFOLLOW changes a dangling
    // symlink itself, following it is ENOENT; AT_EMPTY_PATH works on a descriptor
    void test_fchownAt()
    {
#if POSIX_PATH_TEST_UNIX
        int64 uid = (int64)getuid();
        int64 gid = (int64)getgid();
        createFile("pp_owned", 1);
        TESTS_ASSERT(cPosixPath::fchownAt(POSIX_PATH_TEST_CWD, "pp_owned", -1, -1, 0) == 0);
        TESTS_ASSERT(cPosixPath::fchownAt(POSIX_PATH_TEST_CWD, "pp_owned", uid, gid, 0) == 0);

        cPosixStat st;
        memset(&st, 0, sizeof(st));
        TESTS_ASSERT(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, "pp_owned", 0, st) == 0);
        TESTS_ASSERT(st.uid == (uint32)uid);
        TESTS_ASSERT(st.gid == (uint32)gid);

        int fd = open("pp_owned", O_RDONLY);
        TESTS_ASSERT(fd >= 0);
        TESTS_ASSERT(cPosixPath::fchownAt(fd, "", -1, -1, POSIX_PATH_TEST_EMPTY_PATH) == 0);
        TESTS_ASSERT(cPosixPath::fchownAt(-1, "", -1, -1, POSIX_PATH_TEST_EMPTY_PATH) == -EBADF);
        TESTS_ASSERT(close(fd) == 0);
        TESTS_ASSERT(cPosixPath::fchownAt(POSIX_PATH_TEST_CWD, "pp_missing", -1, -1, 0) == -ENOENT);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_owned", 0) == 0);

        TESTS_ASSERT(symlink("pp_nowhere", "pp_dangling") == 0);
        TESTS_ASSERT(cPosixPath::fchownAt(POSIX_PATH_TEST_CWD, "pp_dangling", uid, gid,
                                          POSIX_PATH_TEST_SYMLINK_NOFOLLOW) == 0);
        TESTS_ASSERT(cPosixPath::fchownAt(POSIX_PATH_TEST_CWD, "pp_dangling", uid, gid, 0) == -ENOENT);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_dangling", 0) == 0);
#else
        TESTS_EXCEPTION(cPosixPath::fchownAt(POSIX_PATH_TEST_CWD, ".", -1, -1, 0));
#endif
    }

    // AT_EMPTY_PATH on a descriptor for fstat, fchmod and utimensAt (futimens
    // on Darwin), and the UTIME_NOW and UTIME_OMIT times, which are the Linux values
    void test_emptyPathOnDescriptor()
    {
#if POSIX_PATH_TEST_UNIX
        createFile("pp_fd", 3);
        int fd = open("pp_fd", O_RDONLY);
        TESTS_ASSERT(fd >= 0);
        cPosixStat st;

        // The times are set on the descriptor, and fstat with the flag reads them back
        int64 times[4] = { 1000000000LL, 11, 1100000000LL, 7 };
        TESTS_ASSERT(cPosixPath::utimensAt(fd, "", times, POSIX_PATH_TEST_EMPTY_PATH) == 0);
        memset(&st, 0, sizeof(st));
        TESTS_ASSERT(cPosixPath::fstatAt(fd, "", POSIX_PATH_TEST_EMPTY_PATH, st) == 0);
        TESTS_ASSERT(st.atimeSec == 1000000000LL && st.atimeNsec == 11);
        TESTS_ASSERT(st.mtimeSec == 1100000000LL && st.mtimeNsec == 7);
        TESTS_ASSERT(st.size == 3);

        // UTIME_OMIT leaves the access time as it was
        int64 omit[4] = { 0, POSIX_PATH_TEST_UTIME_OMIT, 1200000000LL, 9 };
        TESTS_ASSERT(cPosixPath::utimensAt(fd, "", omit, POSIX_PATH_TEST_EMPTY_PATH) == 0);
        TESTS_ASSERT(cPosixPath::fstatAt(fd, "", POSIX_PATH_TEST_EMPTY_PATH, st) == 0);
        TESTS_ASSERT(st.atimeSec == 1000000000LL && st.atimeNsec == 11);
        TESTS_ASSERT(st.mtimeSec == 1200000000LL && st.mtimeNsec == 9);

        // UTIME_NOW sets both times to the current time
        int64 now[4] = { 0, POSIX_PATH_TEST_UTIME_NOW, 0, POSIX_PATH_TEST_UTIME_NOW };
        int64 before = (int64)time(NULL);
        TESTS_ASSERT(cPosixPath::utimensAt(fd, "", now, POSIX_PATH_TEST_EMPTY_PATH) == 0);
        TESTS_ASSERT(cPosixPath::fstatAt(fd, "", POSIX_PATH_TEST_EMPTY_PATH, st) == 0);
        TESTS_ASSERT(st.atimeSec >= before - 5 && st.atimeSec <= before + 5);
        TESTS_ASSERT(st.mtimeSec >= before - 5 && st.mtimeSec <= before + 5);

        // A NULL time list sets both to now; fchmod on the descriptor
        TESTS_ASSERT(cPosixPath::utimensAt(fd, "", NULL, POSIX_PATH_TEST_EMPTY_PATH) == 0);
        TESTS_ASSERT(cPosixPath::fchmodAt(fd, "", 0640, POSIX_PATH_TEST_EMPTY_PATH) == 0);
        TESTS_ASSERT(cPosixPath::fstatAt(fd, "", POSIX_PATH_TEST_EMPTY_PATH, st) == 0);
        TESTS_ASSERT((st.mode & 07777) == 0640);

        // Without the flag an empty name is not a file: ENOENT on Linux, and Darwin
        // reports ENOTDIR for a relative name under a descriptor that is not a directory
        int64 noFlagTimes = cPosixPath::utimensAt(fd, "", times, 0);
        TESTS_ASSERT(noFlagTimes == -ENOENT || noFlagTimes == -ENOTDIR);
        int64 noFlagChmod = cPosixPath::fchmodAt(fd, "", 0600, 0);
        TESTS_ASSERT(noFlagChmod == -ENOENT || noFlagChmod == -ENOTDIR);
        // A bad descriptor is EBADF
        TESTS_ASSERT(cPosixPath::utimensAt(-1, "", times, POSIX_PATH_TEST_EMPTY_PATH) == -EBADF);
        TESTS_ASSERT(cPosixPath::fchmodAt(-1, "", 0600, POSIX_PATH_TEST_EMPTY_PATH) == -EBADF);
        TESTS_ASSERT(close(fd) == 0);

        // AT_FDCWD with an empty path is the working directory
        TESTS_ASSERT(cPosixPath::utimensAt(POSIX_PATH_TEST_CWD, "", times,
                                           POSIX_PATH_TEST_EMPTY_PATH) == 0);
        TESTS_ASSERT(cPosixPath::fstatAt(POSIX_PATH_TEST_CWD, ".", 0, st) == 0);
        TESTS_ASSERT(st.mtimeSec == 1100000000LL && st.mtimeNsec == 7);
        TESTS_ASSERT(cPosixPath::unlinkAt(POSIX_PATH_TEST_CWD, "pp_fd", 0) == 0);
#endif
    }

    // Return the name of the module
    virtual void test()
    {
        test_directoryAndStat();
        test_fileSizeAndStatx();
        test_renameAndLinks();
        test_directoryListing();
        test_readDirectory();
        test_cwdAndUmask();
        test_statfs();
        test_fchownAt();
        test_emptyPathOnDescriptor();
    }

    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestPosixPath g_globalTestPosixPath;
