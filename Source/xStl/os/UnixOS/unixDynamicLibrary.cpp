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
 * unixDynamicLibrary.cpp
 *
 * Unix implementation of cDynamicLibrary over dlopen(3), dlsym(3),
 * dlclose(3) and dlerror(3). Paths are passed to dlopen as UTF-8.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come before xStl/types.h ('uint' macro clash)
#include <dlfcn.h>

#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/array.h"
#include "xStl/data/utf16.h"
#include "xStl/os/dynamicLibrary.h"

// Text used when dlerror() has nothing to say
#define DYNAMIC_LIBRARY_UNKNOWN_ERROR "unknown dynamic library error"

// The dlerror() text is UTF-8 (paths in it are UTF-8 too)
static cString dlErrorText(const char* text)
{
    if (text == NULL || text[0] == '\0')
    {
        return cString(DYNAMIC_LIBRARY_UNKNOWN_ERROR);
    }
    return cString(text);
}

bool cDynamicLibrary::tryOpenUtf16(const char16* path, uint flags)
{
    close();

    // dlopen takes UTF-8
    uint length = cUtf16::length(path);
    uint bytes = cUtf16::utf16ToUtf8(path, length, NULL, 0);
    cSArray<uint8> utf8(bytes + 1);
    cUtf16::utf16ToUtf8(path, length, utf8.getBuffer(), bytes);
    utf8.getBuffer()[bytes] = 0;

    int mode = RTLD_NOW | RTLD_LOCAL;
    if ((flags & OPEN_LAZY) != 0)
    {
        mode = (mode & ~RTLD_NOW) | RTLD_LAZY;
    }
    if ((flags & OPEN_GLOBAL) != 0)
    {
        mode = (mode & ~RTLD_LOCAL) | RTLD_GLOBAL;
    }

    // Clear the previous error, so a NULL result below is reported with its own text
    dlerror();
    m_handle = dlopen((const char*)utf8.getBuffer(), mode);
    if (m_handle == NULL)
    {
        m_error = dlErrorText(dlerror());
        return false;
    }

    m_error = cString();
    return true;
}

void* cDynamicLibrary::findSymbol(const char* name)
{
    if (m_handle == NULL)
    {
        m_error = cString("dynamic library is not open");
        return NULL;
    }

    dlerror();
    void* symbol = dlsym(m_handle, name);
    if (symbol == NULL)
    {
        m_error = dlErrorText(dlerror());
    }
    return symbol;
}

void cDynamicLibrary::close()
{
    if (m_handle != NULL)
    {
        dlclose(m_handle);
        m_handle = NULL;
    }
}

bool cDynamicLibrary::isOpen() const
{
    return m_handle != NULL;
}

void* cDynamicLibrary::getHandle() const
{
    return m_handle;
}

cString cDynamicLibrary::getErrorText() const
{
    return m_error;
}

cString cDynamicLibrary::getPlatformSuffix()
{
#if defined(XSTL_MACOSX)
    return cString(".dylib");
#else
    return cString(".so");
#endif
}
