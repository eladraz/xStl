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
 * dynamicLibrary.cpp
 *
 * The platform-independent part of cDynamicLibrary: the open() wrappers that
 * throw, and the conversion of the path to UTF-16. The loader itself is in
 * UnixOS/unixDynamicLibrary.cpp or WindowsOS/winDynamicLibrary.cpp.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/utf16.h"
#include "xStl/except/exception.h"
#include "xStl/os/dynamicLibrary.h"

// Returned by tryOpen() for a NULL path
#define DYNAMIC_LIBRARY_NO_PATH "no library path"

cDynamicLibrary::cDynamicLibrary() :
    m_handle(NULL)
{
}

cDynamicLibrary::~cDynamicLibrary()
{
    close();
}

void cDynamicLibrary::open(const char* path, uint flags)
{
    if (!tryOpen(path, flags))
    {
        cString msg = m_error;
        XSTL_THROW(cException, msg.getBuffer());
    }
}

void cDynamicLibrary::open(const cString& path, uint flags)
{
    if (!tryOpen(path, flags))
    {
        cString msg = m_error;
        XSTL_THROW(cException, msg.getBuffer());
    }
}

bool cDynamicLibrary::tryOpen(const char* path, uint flags)
{
    close();
    if (path == NULL)
    {
        m_error = cString(DYNAMIC_LIBRARY_NO_PATH);
        return false;
    }

    // Decode the UTF-8 path into UTF-16 (two passes: count, then fill)
    uint length = 0;
    while (path[length] != '\0')
    {
        length++;
    }
    const uint8* utf8 = (const uint8*)path;
    uint units = cUtf16::utf8ToUtf16(utf8, length, NULL, 0);
    cSArray<char16> utf16(units + 1);
    cUtf16::utf8ToUtf16(utf8, length, utf16.getBuffer(), units);
    utf16.getBuffer()[units] = 0;

    return tryOpenUtf16(utf16.getBuffer(), flags);
}

bool cDynamicLibrary::tryOpen(const cString& path, uint flags)
{
    close();

    // unichar is 32 bits on Linux and 16 bits on Windows. A code point above
    // U+FFFF becomes a surrogate pair, and a 16-bit unit is copied as it is.
    cSArray<unichar> source = path.getUnicodeString();
    const unichar* src = source.getBuffer();
    uint sourceLength = path.length();

    uint units = 0;
    for (uint i = 0; i < sourceLength; i++)
    {
        units += ((uint32)src[i] > 0xFFFF) ? 2 : 1;
    }

    cSArray<char16> utf16(units + 1);
    char16* dst = utf16.getBuffer();
    uint out = 0;
    for (uint i = 0; i < sourceLength; i++)
    {
        uint32 codePoint = (uint32)src[i];
        if (codePoint > 0xFFFF)
        {
            codePoint -= 0x10000;
            dst[out++] = (char16)(0xD800 + (codePoint >> 10));
            dst[out++] = (char16)(0xDC00 + (codePoint & 0x3FF));
        }
        else
        {
            dst[out++] = (char16)codePoint;
        }
    }
    dst[out] = 0;

    return tryOpenUtf16(dst, flags);
}
