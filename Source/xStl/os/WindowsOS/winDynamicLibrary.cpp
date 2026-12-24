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

#include "xStl/xStlPrecompiled.h"
// For this file, the WIN32 macro must be defined.
#if defined(WIN32) || defined(_WIN32)

/*
 * W I N D O W S implementation
 *
 * winDynamicLibrary.cpp
 *
 * cDynamicLibrary over LoadLibraryExW, GetProcAddress and FreeLibrary.
 * The path is already UTF-16 (see dynamicLibrary.cpp).
 *
 * Author: Elad Raz <e@eladraz.com>
 */

#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/utf16.h"
#include "xStl/os/dynamicLibrary.h"

#include <windows.h>

// Text used when the system has no message for an error code
#define DYNAMIC_LIBRARY_UNKNOWN_ERROR "unknown dynamic library error"

// Room for FormatMessageW, including the terminating NUL
#define DYNAMIC_LIBRARY_ERROR_CHARS 512

// The system message for 'code' (trailing CR LF removed), as a cString
static cString windowsErrorText(DWORD code)
{
    wchar_t text[DYNAMIC_LIBRARY_ERROR_CHARS];
    text[0] = L'\0';
    DWORD length = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM |
                                  FORMAT_MESSAGE_IGNORE_INSERTS,
                                  NULL, code, 0, text,
                                  DYNAMIC_LIBRARY_ERROR_CHARS, NULL);
    while (length > 0 && text[length - 1] <= L' ')
    {
        length--;
    }
    text[length] = L'\0';
    if (length == 0)
    {
        return cString(DYNAMIC_LIBRARY_UNKNOWN_ERROR);
    }

#ifdef XSTL_UNICODE
    return cString(text);
#else
    char narrow[DYNAMIC_LIBRARY_ERROR_CHARS];
    if (WideCharToMultiByte(CP_ACP, 0, text, -1, narrow, sizeof(narrow),
                            NULL, NULL) == 0)
    {
        return cString(DYNAMIC_LIBRARY_UNKNOWN_ERROR);
    }
    return cString(narrow);
#endif
}

bool cDynamicLibrary::tryOpenUtf16(const char16* path, uint flags)
{
    close();

    // OPEN_LAZY and OPEN_GLOBAL have no LoadLibraryEx equivalent
    (void)flags;

    // A path with a directory part gets LOAD_WITH_ALTERED_SEARCH_PATH, so the
    // library's own dependencies are searched in the library's directory
    const wchar_t* wide = (const wchar_t*)path;
    DWORD loadFlags = 0;
    for (const wchar_t* p = wide; *p != L'\0'; p++)
    {
        if (*p == L'\\' || *p == L'/')
        {
            loadFlags = LOAD_WITH_ALTERED_SEARCH_PATH;
            break;
        }
    }

    HMODULE module = LoadLibraryExW(wide, NULL, loadFlags);
    if (module == NULL)
    {
        m_error = windowsErrorText(GetLastError());
        return false;
    }

    m_handle = (void*)module;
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

    FARPROC symbol = GetProcAddress((HMODULE)m_handle, name);
    if (symbol == NULL)
    {
        m_error = windowsErrorText(GetLastError());
        return NULL;
    }
    return reinterpret_cast<void*>(symbol);
}

void cDynamicLibrary::close()
{
    if (m_handle != NULL)
    {
        FreeLibrary((HMODULE)m_handle);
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
    return cString(".dll");
}

#endif // WIN32 || _WIN32
