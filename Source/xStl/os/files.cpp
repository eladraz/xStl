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
 * @file files.cpp
 * @brief Portable path and whole-file helpers.
 * @author F9 contributors
 */
#if defined(_WIN32) && (defined(XSTL_UNICODE) || defined(_UNICODE)) && !defined(UNICODE)
#define UNICODE
#endif
#include "xStl/xStlPrecompiled.h"
#include "xStl/os/files.h"
#if defined(__linux__)
#include <dirent.h>
#include <errno.h>
#elif defined(XSTL_MACOSX)
#include <fcntl.h>
#include <limits.h>
#endif
#include "xStl/os/file.h"
#include "xStl/os/filename.h"
#include "xStl/os/posixPath.h"

cString cFiles::decode(const cNString& bytes)
{
    const cString16 text = cString16::fromUtf8(bytes);
#ifndef XSTL_UNICODE
    return cString(text.toUtf8().getBuffer());
#else
    cString result;
    character* out = result.getBuffer(text.length() + 1);
    uint count = 0;
    for (uint i = 0; i < text.length(); i++)
    {
        uint32 ch = text.getBuffer()[i];
        if (sizeof(character) > 2 && ch >= 0xd800 && ch <= 0xdbff && i + 1 < text.length())
        {
            ch = 0x10000 + ((ch - 0xd800) << 10) + text.getBuffer()[++i] - 0xdc00;
        }
        out[count++] = (character)ch;
    }
    out[count] = 0;
    result.rearrangeStringVector();
    return result;
#endif
}

static cString separators(cString path)
{
#ifdef XSTL_WINDOWS
    path.replace("\\", "/");
#endif
    return path;
}

static bool rooted(const cString& path)
{
#ifdef XSTL_WINDOWS
    if (path.length() > 2 && path[1] == ':' && path[2] == '/')
        return true;
#endif
    return path.length() && path[0] == '/';
}

cString cFiles::join(const cString& dir, const cString& path)
{
    const cString name = separators(path);
    if (rooted(name) || !dir.length())
        return name;
    return separators(dir) + (dir.right(1) == "/" ? "" : "/") + name;
}

static cArray<cString> components(const cString& path)
{
    cArray<cString> parts;
    for (uint i = 0; i < path.length();)
    {
        uint end = i;
        while (end < path.length() && path[end] != '/')
            end++;
        const cString part = path.mid(i, end - i);
        if (part == "..")
        {
            if (!parts.isEmpty())
                parts.removeLast();
        }
        else if (part.length() && part != ".")
            parts.append(part);
        i = end + 1;
    }
    return parts;
}

static cString prefix(const cString& path)
{
#ifdef XSTL_WINDOWS
    if (path.left(2) == "//")
        return "//";
    if (path.length() > 2 && path[1] == ':')
        return path.left(3);
#endif
    return "/";
}

cString cFiles::absolute(const cString& path)
{
    cString full = separators(path);
    if (!rooted(full))
        full = join(separators(cFilename::getCurrentDirectory().getFullPath()), full);
    cString result = prefix(full);
    const cArray<cString> parts = components(full.mid(result.length(), full.length() - result.length()));
    for (uint i = 0; i < parts.getSize(); i++)
        result = join(result, parts[i]);
#ifdef XSTL_MACOSX
    // Darwin returns a physical current directory even when the user
    // entered through /tmp or /var. Resolve the volume's top-level alias
    // before comparing paths. Preserve links inside the workspace.
    if (!parts.isEmpty())
    {
        const cString first = join("/", parts[0]);
        char link[PATH_MAX];
        const int64 size =
            cPosixPath::readlinkAt(AT_FDCWD, cUtf16::toUtf8(first).getBuffer(), link, sizeof(link));
        if (size > 0 && size < (int64)sizeof(link))
        {
            const cString target = decode(cNString(link, (uint)size));
            result = join("/", target) + result.right(result.length() - first.length());
        }
    }
#endif
    return result;
}

cString cFiles::base(const cString& path)
{
    const cString name = separators(path);
    const uint slash = name.rfind("/");
    return slash >= name.length() ? name : name.right(name.length() - slash - 1);
}

cString cFiles::parent(const cString& path)
{
    const cString full = absolute(path);
    const uint slash = full.rfind("/");
    return slash < prefix(full).length() ? prefix(full) : full.left(slash);
}

cString cFiles::relative(const cString& dir, const cString& path)
{
    const cString from = absolute(dir);
    const cString to = absolute(path);
    if (prefix(from) != prefix(to))
        return to;
    const cArray<cString> a = components(from);
    const cArray<cString> b = components(to);
    uint common = 0;
    while (common < a.getSize() && common < b.getSize() && a[common] == b[common])
        common++;
    cString result;
    for (uint i = common; i < a.getSize(); i++)
        result = join(result, "..");
    for (uint i = common; i < b.getSize(); i++)
        result = join(result, b[i]);
    return result.length() ? result : cString(".");
}

bool cFiles::exists(const cString& path)
{
#ifdef XSTL_WINDOWS
    return GetFileAttributes(path.getBuffer()) != INVALID_FILE_ATTRIBUTES;
#else
    return cPosixPath::faccessAt(-100, cUtf16::toUtf8(path).getBuffer(), 0, 0) == 0;
#endif
}

bool cFiles::directory(const cString& path)
{
#ifdef XSTL_WINDOWS
    const DWORD flags = GetFileAttributes(path.getBuffer());
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY);
#else
    cPosixStat info;
    return cPosixPath::fstatAt(-100, cUtf16::toUtf8(path).getBuffer(), 0, info) == 0 &&
           (info.mode & 0170000) == 0040000;
#endif
}

bool cFiles::createDirectory(const cString& path)
{
    if (directory(path))
        return true;
    const cString up = parent(path);
    if (up == path || !createDirectory(up))
        return false;
#ifdef XSTL_WINDOWS
    return CreateDirectory(path.getBuffer(), NULL) || directory(path);
#else
    return cPosixPath::mkdirAt(-100, cUtf16::toUtf8(path).getBuffer(), 0777) == 0 ||
           directory(path);
#endif
}

bool cFiles::list(const cString& path, cArray<cString>& names)
{
#ifdef XSTL_WINDOWS
    WIN32_FIND_DATA info;
    HANDLE handle = FindFirstFile(join(path, "*").getBuffer(), &info);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    do
    {
        const cString name(info.cFileName);
        if (name != "." && name != "..")
            names.append(name);
    } while (FindNextFile(handle, &info));
    FindClose(handle);
#elif defined(__linux__)
    // readdir handles variable-length Linux directory records and their padding.
    DIR* dir = opendir(cUtf16::toUtf8(path).getBuffer());
    if (!dir)
        return false;
    for (;;)
    {
        errno = 0;
        const dirent* entry = readdir(dir);
        if (!entry)
        {
            const int error = errno;
            closedir(dir);
            return error == 0;
        }
        const cString name = decode(entry->d_name);
        if (name != "." && name != "..")
            names.append(name);
    }
#else
    cFile dir;
    int error;
    cList<cPosixDirEntry> entries;
    if (!dir.tryOpen(path, cFile::READ, error) ||
        cPosixPath::readDirectory(dir.getHandle(), entries) < 0)
        return false;
    for (cList<cPosixDirEntry>::iterator i = entries.begin(); i != entries.end(); i++)
    {
        const cString name = decode((*i).name);
        if (name != "." && name != "..")
            names.append(name);
    }
#endif
    return true;
}

bool cFiles::readBytes(const cString& path, cBuffer& bytes, uint limit)
{
    XSTL_TRY
    {
#ifndef XSTL_WINDOWS
        cPosixStat info;
        if (cPosixPath::fstatAt(-100, cUtf16::toUtf8(path).getBuffer(), 0, info) < 0 ||
            (info.mode & 0170000) != 0100000 || info.size > limit)
            return false;
#endif
        cFile file;
        int error;
        if (!file.tryOpen(path, cFile::READ | cFile::SHARE_READ, error))
            return false;
        const uint length = file.length();
        if (length > limit)
            return false;
        bytes.changeSize(length);
        uint done = 0;
        while (done < length)
        {
            const uint got = file.read(bytes.getBuffer() + done, length - done);
            if (!got)
                return false;
            done += got;
        }
        return true;
    }
    XSTL_CATCH(...)
    {
        return false;
    }
}

bool cFiles::read(const cString& path, cString& data)
{
    XSTL_TRY
    {
        cBuffer raw;
        if (!readBytes(path, raw))
            return false;
        for (uint i = 0; i < raw.getSize(); ++i)
            if (!raw[i])
                return false;
        const cNString bytes(raw.getSize() ? (const char*)raw.getBuffer() : "", raw.getSize());
        const cString text = decode(bytes);
        if (cUtf16::toUtf8(text) != bytes)
            return false;
        data = text;
        return true;
    }
    XSTL_CATCH(...)
    {
        return false;
    }
}

bool cFiles::write(const cString& path, const cString& data, bool force)
{
    if (!path.length() || (!force && exists(path)))
        return false;
    cString temp;
    bool owned = false;
    XSTL_TRY
    {
        {
            cFile file;
            int error;
            for (uint i = 0; i < 100 && !owned; i++)
            {
                temp = path + ".tmp-" + cString(i);
                owned = file.tryOpen(temp, cFile::CREATE | cFile::WRITE | cFile::EXCLUSIVE, error);
            }
            if (!owned)
                return false;
            const cNString bytes = cUtf16::toUtf8(data);
            if (bytes.length())
                file.writeAll(bytes.getBuffer(), bytes.length());
            file.flush();
        }
#ifdef XSTL_WINDOWS
        if (MoveFileEx(temp.getBuffer(), path.getBuffer(), force ? MOVEFILE_REPLACE_EXISTING : 0))
            return true;
#else
        const cNString dest = cUtf16::toUtf8(path);
        const cNString src = cUtf16::toUtf8(temp);
        cPosixStat info;
        if (force && !cPosixPath::fstatAt(-100, dest.getBuffer(), 0, info) &&
            cPosixPath::fchmodAt(-100, src.getBuffer(), info.mode & 0777, 0) < 0)
        {
            cFile::deleteFile(temp);
            return false;
        }
        if (cPosixPath::renameAt2(-100, src.getBuffer(), -100, dest.getBuffer(), force ? 0 : 1) ==
            0)
            return true;
#endif
    }
    XSTL_CATCH(...)
    {
    }
    if (owned)
        cFile::deleteFile(temp);
    return false;
}
