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

#ifndef __TBA_STL_OS_DYNAMIC_LIBRARY_H
#define __TBA_STL_OS_DYNAMIC_LIBRARY_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file dynamicLibrary.h
 * @brief Loading of dynamic libraries (dlopen on Unix, LoadLibraryEx on
 *    Windows).
 *
 * @details A cDynamicLibrary owns one loaded library: a dlopen() handle on
 *    Unix and an HMODULE on Windows. The destructor unloads it. The object is
 *    not copyable, because two owners would release the same handle.
 *
 *    A path given as 'const char*' is UTF-8 on every platform. A path given
 *    as cString is converted from its UTF-16 (or wide) characters.
 *
 *    OPEN_LAZY and OPEN_GLOBAL are Unix dlopen() flags. Windows accepts them
 *    and ignores them, because LoadLibraryEx has no equivalent.
 *
 * @author Elad Raz
 */

#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/utf16.h"

/**
 * @brief One dynamic library loaded with dlopen(3) or LoadLibraryExW.
 */
class cDynamicLibrary
{
public:
    /** @brief open() flags. The default on Unix is RTLD_NOW | RTLD_LOCAL. */
    enum
    {
        /** Resolve undefined symbols lazily (RTLD_LAZY) instead of at load. Unix only. */
        OPEN_LAZY = 1,
        /** Make the symbols visible to later loads (RTLD_GLOBAL). Unix only. */
        OPEN_GLOBAL = 2
    };

    /** @brief Creates a closed object. */
    cDynamicLibrary();

    /** @brief Closes the library, if it is open. */
    ~cDynamicLibrary();

    /**
     * @brief Open 'path'. An object that is already open is closed first.
     * @throw cException with getErrorText() as the message when the library
     *    cannot be loaded.
     */
    void open(const char* path, uint flags = 0);

    /** @brief Same as open(const char*), with a cString path. */
    void open(const cString& path, uint flags = 0);

    /**
     * @brief Same as open() but reports failure through the return value.
     * @return true when the library is open. On false, getErrorText() holds
     *    the host's message.
     */
    bool tryOpen(const char* path, uint flags = 0);

    /** @brief Same as tryOpen(const char*), with a cString path. */
    bool tryOpen(const cString& path, uint flags = 0);

    /**
     * @brief Look up 'name' in the library (dlsym or GetProcAddress).
     * @return The address of the symbol, or NULL when it is missing or the
     *    library is not open. A failed lookup sets getErrorText().
     */
    void* findSymbol(const char* name);

    /**
     * @brief Unload the library. Closing a closed object does nothing, so
     *    calling it twice is harmless.
     */
    void close();

    /** @brief true while a library is open. */
    bool isOpen() const;

    /** @brief The raw handle (dlopen handle or HMODULE), or NULL when closed. */
    void* getHandle() const;

    /**
     * @brief The host's message for the last failed open() or findSymbol().
     *    Empty after a successful open().
     */
    cString getErrorText() const;

    /**
     * @brief The file name suffix of a dynamic library on this platform:
     *    ".so" on Linux, ".dylib" on macOS and ".dll" on Windows.
     */
    static cString getPlatformSuffix();

private:
    // Not copyable
    cDynamicLibrary(const cDynamicLibrary& other);
    cDynamicLibrary& operator=(const cDynamicLibrary& other);

    // Opens a NUL-terminated UTF-16 path. Each platform converts it to its own
    // path encoding (UTF-8 on Unix, unchanged on Windows) and loads the library.
    bool tryOpenUtf16(const char16* path, uint flags);

    void* m_handle;
    cString m_error;
};

/** @} */

#endif //__TBA_STL_OS_DYNAMIC_LIBRARY_H
