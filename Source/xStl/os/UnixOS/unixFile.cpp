/*
 * Copyright (c) 2008-2016, Integrity Project Ltd. All rights reserved.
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
 * unixFile.cpp
 *
 * Implementation file for UNIX based system
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#ifdef __APPLE__
#include <sys/types.h>
#endif

#include "xStl/types.h"
#include "xStl/except/trace.h"
#include "xStl/stream/basicIO.h"
#include "xStl/os/os.h"
#include "xStl/os/osdef.h"
#include "xStl/os/file.h"
#include "xStl/data/utf16.h"
#include "xStl/os/fileException.h"

#ifndef XSTL_LINUX
    #error "UNIX source file"
#endif

// Linux version
#undef __USE_MISC

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>

/*
 * Open the file without throwing. Returns INVALID_FILE_HANDLE on failure and
 * leaves the reason in errno (the callers read it right after the call).
 */
static int openFileHandle(const cString& filename, const uint flags)
{
    #ifdef XSTL_MACOSX
        // Files on MAC are automatically 64bit
        int o_flags = 0;
    #else
        int o_flags = O_LARGEFILE;
    #endif

    if (flags & cFile::READ)
        o_flags|= O_RDONLY;

    if (flags & cFile::WRITE)
        o_flags|= O_WRONLY;

    if ((flags & cFile::READWRITE) == cFile::READWRITE)
        o_flags = O_RDWR;

    if (flags & cFile::APPEND)
        o_flags|= O_APPEND;

    if (flags & cFile::PRIVATE)
    {
#ifdef O_NOFOLLOW
        o_flags |= O_NOFOLLOW | O_NONBLOCK;
#else
        errno = ENOTSUP;
        return INVALID_FILE_HANDLE;
#endif
    }

    const cNString path = cUtf16::toUtf8(filename);
    if (flags & cFile::CREATE)
    {
        // O_TRUNC requires write access. Keep CREATE with a read-only
        // result working without relying on O_RDONLY | O_TRUNC.
        if (!(flags & (cFile::APPEND | cFile::WRITE | cFile::READWRITE)) &&
            !(flags & (cFile::PRIVATE | cFile::EXCLUSIVE)))
        {
            int created = ::open(path.getBuffer(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
            if (created < 0)
                return INVALID_FILE_HANDLE;
            ::close(created);
            return ::open(path.getBuffer(), o_flags);
        }
        o_flags |= O_CREAT;
        if (flags & cFile::EXCLUSIVE) o_flags |= O_EXCL;
        if (!(flags & cFile::APPEND) && (flags & (cFile::WRITE | cFile::READWRITE)) &&
            !(flags & cFile::PRIVATE))
            o_flags |= O_TRUNC;
    }
    int handle = ::open(path.getBuffer(), o_flags, flags & cFile::PRIVATE ? 0600 : 0666);
    if (handle == INVALID_FILE_HANDLE || !(flags & cFile::PRIVATE)) return handle;
    struct stat info;
    if (fstat(handle, &info) || !S_ISREG(info.st_mode) || info.st_nlink != 1 ||
        info.st_uid != geteuid())
    {
        errno = EACCES;
        ::close(handle);
        return INVALID_FILE_HANDLE;
    }
    if (fchmod(handle, 0600)) { ::close(handle); return INVALID_FILE_HANDLE; }
    if ((flags & cFile::CREATE) && !(flags & cFile::APPEND) &&
        (flags & (cFile::WRITE | cFile::READWRITE)) &&
        (ftruncate(handle, 0) || lseek(handle, 0, SEEK_SET) < 0))
    {
        ::close(handle);
        return INVALID_FILE_HANDLE;
    }
    return handle;
}

cFile::cFile(const cString& filename,
             const uint flags /* = cFile::READ */) :
    m_handle(INVALID_FILE_HANDLE)
{
    int handle = openFileHandle(filename, flags);

    // Test for open errors
    if (handle == INVALID_FILE_HANDLE)
    {
    cString msg = cOS::getLastErrorString() + ": " + filename;
        XSTL_THROW(cFileException, msg.getBuffer());
    }

    openHandle(handle, flags, true);
}

cFile::cFile() :
    m_handle(INVALID_FILE_HANDLE),
    m_isReadable(false),
    m_isWriteable(false),
    m_closeHandle(false)
{
}

bool cFile::tryOpen(const cString& name, const uint flags, int& osError)
{
    osError = 0;
    if (isOpen())
    {
        osError = EBUSY;
        return false;
    }

    int handle = openFileHandle(name, flags);
    if (handle == INVALID_FILE_HANDLE)
    {
        osError = errno;
        return false;
    }

    openHandle(handle, flags, true);
    return true;
}

cFile::cFile(cOSDef::fileHandle handle,
             const uint flags /* = cFile::READ */,
             bool closeHandle /* = true */) :
    m_handle(INVALID_FILE_HANDLE)
{
    openHandle(handle, flags, closeHandle);
}

bool cFile::isFileExist(const cString& filename)
{
    // Check if the file exists
    struct stat st;
    if (stat(cUtf16::toUtf8(filename).getBuffer(), &st) == 0)
    {
        // Return true on all types of files/devices except directories
        return !S_ISDIR(st.st_mode);
    }

    return false;
}

bool cFile::deleteFile(const cString& filename)
{
    return (::unlink(cUtf16::toUtf8(filename).getBuffer()) == 0);
}

bool cFile::renameFile(const cString& from, const cString& to)
{
    return (::rename(cUtf16::toUtf8(from).getBuffer(),
                     cUtf16::toUtf8(to).getBuffer()) == 0);
}

bool cFile::isTerminal(StandardStream stream)
{
    int fd = -1;
    switch (stream)
    {
    case STANDARD_INPUT:
        fd = STDIN_FILENO;
        break;
    case STANDARD_OUTPUT:
        fd = STDOUT_FILENO;
        break;
    case STANDARD_ERROR:
        fd = STDERR_FILENO;
        break;
    }
    return (fd >= 0) && (isatty(fd) == 1);
}

cFile& cFile::getStandardStream(StandardStream stream)
{
    // The objects are never closing their handles (closeHandle=false)
    static cFile standardInput(STDIN_FILENO, cFile::READ, false);
    static cFile standardOutput(STDOUT_FILENO, cFile::WRITE, false);
    static cFile standardError(STDERR_FILENO, cFile::WRITE, false);

    switch (stream)
    {
    case STANDARD_INPUT:
        return standardInput;
    case STANDARD_OUTPUT:
        return standardOutput;
    case STANDARD_ERROR:
        return standardError;
    }
    XSTL_THROW(cFileException, XSTL_STRING("Unknown standard stream."));
}

bool cFile::isOpen() const
{
    return (m_handle != INVALID_FILE_HANDLE);
}

void cFile::openHandle(const cOSDef::fileHandle& handle,
                       const uint flags /* = cFile::READ*/,
                       bool closeHandle /* = true*/)
{
    ASSERT(!isOpen());
    if (handle == INVALID_FILE_HANDLE)
    {
        XSTL_THROW(cFileException, XSTL_STRING("Unable to open the file."));
    }
    m_handle = handle;
    m_closeHandle = closeHandle;
    m_isReadable = m_isWriteable = false;

    // Exception filter
    if (flags & READ)
        m_isReadable = TRUE;

    if (flags & WRITE)
        m_isWriteable = TRUE;

    if (flags & READWRITE)
    {
        m_isReadable = m_isWriteable = true;
    }
}

cFile::~cFile()
{
    // Test if the file is opened
    if (isOpen())
    {
        flush();
        // UNIX version
        if (m_closeHandle)
            ::close(m_handle);
        // Reset data (Legacy code)
        m_handle = INVALID_FILE_HANDLE;
        m_isReadable  = FALSE;
        m_isWriteable = FALSE;
    }
}

uint cFile::read(void *buffer, const uint length)
{
    ASSERT(isOpen());
    CHECK(m_isReadable);

    ssize_t bytesRead = ::read(m_handle, buffer, length);

    // Test for errors
    if (bytesRead < 0)
    {
        XSTL_THROW(cFileException, XSTL_STRING("Reading from file failed."));
    }

    return (uint)bytesRead;
}

uint cFile::write(const void *buffer, const uint length)
{
    ASSERT(isOpen());
    CHECK(m_isWriteable);

    ssize_t written = ::write(m_handle, buffer, length);
    if (written < 0)
    {
        /* There was an error */
        XSTL_THROW(cFileException, XSTL_STRING("Writing to file failed."));
    }

    return (uint)written;
}

void cFile::writeAll(const void *buffer, const uint length)
{
    ASSERT(isOpen());
    CHECK(m_isWriteable);

    const uint8 *cursor = static_cast<const uint8 *>(buffer);
    uint remaining = length;
    while (remaining > 0)
    {
        ssize_t written = ::write(m_handle, cursor, remaining);
        if (written < 0)
        {
            if (errno == EINTR)
                continue;
            cString msg = cOS::getLastErrorString();
            XSTL_THROW(cFileException, msg.getBuffer());
        }
        if (written == 0)
        {
            XSTL_THROW(cFileException, XSTL_STRING("Writing to file failed."));
        }
        cursor += written;
        remaining -= (uint)written;
    }
}

uint cFile::length() const
{
    ASSERT(isOpen());

    // One metadata query leaves the shared file position untouched.
    struct stat info;
    if (fstat(m_handle, &info) == 0 && S_ISREG(info.st_mode))
        return (uint)info.st_size;

    // Preserve the existing behavior for seekable devices.
    const off_t position = lseek(m_handle, 0, SEEK_CUR);
    if (position == (off_t)-1)
        XSTL_THROW(cFileException, XSTL_STRING("Unable to get the file position"));
    const off_t end = lseek(m_handle, 0, SEEK_END);
    if (end == (off_t)-1 || lseek(m_handle, position, SEEK_SET) == (off_t)-1)
        XSTL_THROW(cFileException, XSTL_STRING("Unable to get the file size"));
    return (uint)end;
}

void cFile::flush()
{
    ASSERT(isOpen());

    // UNIX version
    fsync(m_handle);
}

uint cFile::getPointer() const
{
    ASSERT(isOpen());

    // UNIX version
    return lseek(m_handle, 0, SEEK_CUR);
}

uint64 cFile::getPointer64() const
{
    ASSERT(isOpen());

    // UNIX version
    #ifdef XSTL_MACOSX
        // MAC has an off_t of 64bit by default
        return lseek(m_handle, 0, SEEK_CUR);
    #else
        return lseek64(m_handle, 0, SEEK_CUR);
    #endif // XSTL_MACOSX
}

void cFile::seek(const int distance, const basicInput::seekMethod method)
{
    ASSERT(isOpen());

    int iMoveMethod;

    if (method == basicInput::IO_SEEK_SET) iMoveMethod = SEEK_SET;
    if (method == basicInput::IO_SEEK_CUR) iMoveMethod = SEEK_CUR;
    if (method == basicInput::IO_SEEK_END) iMoveMethod = SEEK_END;

    off_t filePosition = lseek(m_handle, distance, iMoveMethod);
    if (filePosition == (off_t)-1)
    {
        XSTL_THROW(cFileException, EXCEPTION_SEEK_ERROR);
    }
}

void cFile::seek64(const int64 distance, const basicInput::seekMethod method)
{
    ASSERT(isOpen());

    int iMoveMethod;

    if (method == basicInput::IO_SEEK_SET) iMoveMethod = SEEK_SET;
    if (method == basicInput::IO_SEEK_CUR) iMoveMethod = SEEK_CUR;
    if (method == basicInput::IO_SEEK_END) iMoveMethod = SEEK_END;

#ifdef XSTL_MACOSX
    // MAC has an off_t of 64bit by default
    off_t filePosition = lseek(m_handle, distance, iMoveMethod);
    if (filePosition == ((off_t)-1))
#else
    off64_t filePosition = lseek64(m_handle, distance, iMoveMethod);
    if (filePosition == ((off64_t)-1))
#endif // XSTL_MACOSX

    {
        XSTL_THROW(cFileException, EXCEPTION_SEEK_ERROR);
    }
}

const cOSDef::fileHandle& cFile::getHandle() const
{
    return m_handle;
}

bool cFile::isOpenForWrite()
{
    return m_isWriteable;
}

bool cFile::isOpenForRead()
{
    return m_isReadable;
}
