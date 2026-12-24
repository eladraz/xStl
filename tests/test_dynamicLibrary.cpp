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
 * test_dynamicLibrary.cpp
 *
 * Tests cDynamicLibrary. On Unix the library is the shared object
 * dynamicLibrary_fixture.c, whose path the test CMake project passes as
 * XSTL_DYNAMICLIB_FIXTURE_PATH (the autotools build passes none, so the Unix
 * tests are not registered there). On Windows the library is kernel32.dll.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

#include "xStl/types.h"
#include "xStl/data/string.h"
#include "tests.h"

#if defined(XSTL_DYNAMICLIB_FIXTURE_PATH) || defined(WIN32)

#include "xStl/os/dynamicLibrary.h"

#if defined(WIN32)
#include <windows.h>
#endif

#if defined(XSTL_DYNAMICLIB_FIXTURE_PATH)
// Exported by the fixture
#define DYNLIB_ANSWER_NAME "dynlib_answer"
#define DYNLIB_ANSWER_VALUE (42)
#define DYNLIB_DATA_NAME "dynlib_data_value"
#define DYNLIB_DATA_VALUE (1234)

// Not exported by anything
#define DYNLIB_MISSING_NAME "dynlib_no_such_symbol"

typedef int (*dynlib_answer_fn)(void);
#endif

// A file that does not exist
#define DYNLIB_MISSING_PATH "/nonexistent/xstl/dynlib_missing.so"
#define DYNLIB_MISSING_WINDOWS_PATH "xstl_no_such_library_dynlib.dll"

class cTestDynamicLibrary : public cTestObject {
public:
#if defined(XSTL_DYNAMICLIB_FIXTURE_PATH)
    void test_openCallAndData()
    {
        cDynamicLibrary lib;
        TESTS_ASSERT(!lib.isOpen());
        lib.open(XSTL_DYNAMICLIB_FIXTURE_PATH);
        TESTS_ASSERT(lib.isOpen());
        TESTS_ASSERT(lib.getHandle() != NULL);
        TESTS_ASSERT(lib.getErrorText().length() == 0);

        dynlib_answer_fn answer =
            (dynlib_answer_fn)lib.findSymbol(DYNLIB_ANSWER_NAME);
        TESTS_ASSERT(answer != NULL);
        TESTS_ASSERT(answer() == DYNLIB_ANSWER_VALUE);

        int* data = (int*)lib.findSymbol(DYNLIB_DATA_NAME);
        TESTS_ASSERT(data != NULL);
        TESTS_ASSERT(*data == DYNLIB_DATA_VALUE);
    }

    void test_cStringPath()
    {
        cDynamicLibrary lib;
        lib.open(cString(XSTL_DYNAMICLIB_FIXTURE_PATH));
        TESTS_ASSERT(lib.isOpen());
        dynlib_answer_fn answer =
            (dynlib_answer_fn)lib.findSymbol(DYNLIB_ANSWER_NAME);
        TESTS_ASSERT(answer != NULL);
        TESTS_ASSERT(answer() == DYNLIB_ANSWER_VALUE);
        TESTS_ASSERT(lib.tryOpen(cString(DYNLIB_MISSING_PATH)) == false);
    }

    void test_missingSymbol()
    {
        cDynamicLibrary lib;
        lib.open(XSTL_DYNAMICLIB_FIXTURE_PATH);
        TESTS_ASSERT(lib.findSymbol(DYNLIB_MISSING_NAME) == NULL);
        TESTS_ASSERT(lib.getErrorText().length() > 0);

        // A closed object has no symbols
        lib.close();
        TESTS_ASSERT(lib.findSymbol(DYNLIB_ANSWER_NAME) == NULL);
        TESTS_ASSERT(lib.getErrorText().length() > 0);
    }

    void test_missingFileThrows()
    {
        cDynamicLibrary lib;
        TESTS_EXCEPTION(lib.open(DYNLIB_MISSING_PATH));
        TESTS_ASSERT(!lib.isOpen());
        TESTS_ASSERT(lib.getHandle() == NULL);
        TESTS_ASSERT(lib.getErrorText().length() > 0);
    }

    void test_tryOpenReportsFalse()
    {
        cDynamicLibrary lib;
        TESTS_ASSERT(!lib.tryOpen(DYNLIB_MISSING_PATH));
        TESTS_ASSERT(!lib.isOpen());
        TESTS_ASSERT(lib.getErrorText().length() > 0);

        // A later success clears the error text
        TESTS_ASSERT(lib.tryOpen(XSTL_DYNAMICLIB_FIXTURE_PATH));
        TESTS_ASSERT(lib.getErrorText().length() == 0);
    }

    void test_closeReopen()
    {
        cDynamicLibrary lib;
        lib.open(XSTL_DYNAMICLIB_FIXTURE_PATH);
        lib.close();
        TESTS_ASSERT(!lib.isOpen());
        TESTS_ASSERT(lib.getHandle() == NULL);

        lib.open(XSTL_DYNAMICLIB_FIXTURE_PATH);
        dynlib_answer_fn answer =
            (dynlib_answer_fn)lib.findSymbol(DYNLIB_ANSWER_NAME);
        TESTS_ASSERT(answer != NULL);
        TESTS_ASSERT(answer() == DYNLIB_ANSWER_VALUE);
        lib.close();
    }

    void test_doubleCloseAndOpenTwice()
    {
        cDynamicLibrary lib;
        lib.close();
        lib.close();
        TESTS_ASSERT(!lib.isOpen());

        // Opening an open object replaces the handle
        lib.open(XSTL_DYNAMICLIB_FIXTURE_PATH);
        lib.open(XSTL_DYNAMICLIB_FIXTURE_PATH, cDynamicLibrary::OPEN_LAZY |
                                               cDynamicLibrary::OPEN_GLOBAL);
        TESTS_ASSERT(lib.isOpen());
        TESTS_ASSERT(lib.findSymbol(DYNLIB_ANSWER_NAME) != NULL);
        lib.close();
        lib.close();
        TESTS_ASSERT(!lib.isOpen());
    }

    void test_unixPlatformSuffix()
    {
        cString suffix = cDynamicLibrary::getPlatformSuffix();
        TESTS_ASSERT(suffix.length() > 1);
        TESTS_ASSERT(suffix[0] == '.');
    }
#endif

#if defined(WIN32)
    void test_windowsKernel32()
    {
        cDynamicLibrary lib;
        TESTS_ASSERT(lib.tryOpen("kernel32.dll"));
        TESTS_ASSERT(lib.isOpen());
        TESTS_ASSERT(lib.getErrorText().length() == 0);

        // The symbol is the same function the process calls directly
        typedef DWORD (WINAPI* processIdFn)(void);
        processIdFn getProcessId =
            (processIdFn)lib.findSymbol("GetCurrentProcessId");
        TESTS_ASSERT(getProcessId != NULL);
        TESTS_ASSERT(getProcessId() == GetCurrentProcessId());

        // A cString path is the same library
        lib.close();
        lib.open(cString("kernel32.dll"));
        TESTS_ASSERT(lib.findSymbol("GetCurrentProcessId") != NULL);

        // A missing symbol gives NULL and a message
        TESTS_ASSERT(lib.findSymbol("xstl_no_such_symbol_dynlib") == NULL);
        TESTS_ASSERT(lib.getErrorText().length() > 0);
    }

    void test_windowsMissingDll()
    {
        cDynamicLibrary lib;
        TESTS_ASSERT(!lib.tryOpen(DYNLIB_MISSING_WINDOWS_PATH));
        TESTS_ASSERT(!lib.isOpen());
        TESTS_ASSERT(lib.getErrorText().length() > 0);
        TESTS_ASSERT(!lib.tryOpen(cString(DYNLIB_MISSING_WINDOWS_PATH)));
        TESTS_EXCEPTION(lib.open(DYNLIB_MISSING_WINDOWS_PATH));
        TESTS_ASSERT(cDynamicLibrary::getPlatformSuffix() == cString(".dll"));
    }
#endif

    virtual void test()
    {
#if defined(XSTL_DYNAMICLIB_FIXTURE_PATH)
        test_openCallAndData();
        test_cStringPath();
        test_missingSymbol();
        test_missingFileThrows();
        test_tryOpenReportsFalse();
        test_closeReopen();
        test_doubleCloseAndOpenTwice();
        test_unixPlatformSuffix();
#endif
#if defined(WIN32)
        test_windowsKernel32();
        test_windowsMissingDll();
#endif
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestDynamicLibrary g_globalTestDynamicLibrary;

#endif
