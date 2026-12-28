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
 * test_processorFeatures.cpp
 *
 * Tests cProcessorFeatures. The answers depend on the host, so the test checks
 * consistency only:
 *  - repeated queries of every feature agree;
 *  - an x86 host never reports an ARM64 feature, and an ARM64 host never
 *    reports an X86 feature;
 *  - values outside the enumeration report false;
 *  - on Linux x86 the SSE4.1, FMA3 and POPCNT answers agree with the flags
 *    of /proc/cpuinfo (skipped if the file is not readable).
 * The detected values are printed for the host.
 */

// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#if defined(__linux__)
    #include <stdio.h>
    #include <string.h>
#endif

#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"
#include "xStl/stream/ioStream.h"
#include "tests.h"

// Architecture of the host this test is built for
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    #define PF_TEST_X86_HOST 1
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
    #define PF_TEST_ARM64_HOST 1
#endif

#define PF_TEST_FEATURE_COUNT (cProcessorFeatures::X86_POPCNT + 1)

class cTestProcessorFeatures : public cTestObject {
public:
#if defined(__linux__) && defined(PF_TEST_X86_HOST)
    // True if the space-separated token @a name is in a /proc/cpuinfo flags line
    static bool lineHasFlag(const char* line, const char* name)
    {
        size_t length = strlen(name);
        const char* p = line;
        while ((p = strstr(p, name)) != NULL)
        {
            bool startsToken = (p > line) && (p[-1] == ' ' || p[-1] == '\t');
            char after = p[length];
            bool endsToken = (after == ' ' || after == '\n' || after == '\r' || after == '\0');
            if (startsToken && endsToken)
                return true;
            p += length;
        }
        return false;
    }

    // Compare one feature with the flag of the same name, if the line is known
    void checkCpuinfoFlag(const char* line, const char* flag, cProcessorFeatures::Feature feature)
    {
        bool expected = lineHasFlag(line, flag);
        bool actual = cProcessorFeatures::isSupported(feature);
        if (expected != actual)
        {
            cout << "cProcessorFeatures disagrees with /proc/cpuinfo flag '" << flag << "'" << endl;
        }
        TESTS_ASSERT_EQUAL(actual, expected);
    }
#endif

    // Repeated queries agree, for every feature
    void test_consistency()
    {
        for (int i = 0; i < PF_TEST_FEATURE_COUNT; i++)
        {
            cProcessorFeatures::Feature feature = (cProcessorFeatures::Feature)i;
            bool first = cProcessorFeatures::isSupported(feature);
            for (int round = 0; round < 3; round++)
                TESTS_ASSERT_EQUAL(cProcessorFeatures::isSupported(feature), first);
        }
    }

    // A feature of another architecture is never reported
    void test_architecture()
    {
#if !defined(PF_TEST_ARM64_HOST)
        TESTS_ASSERT(!cProcessorFeatures::isSupported(cProcessorFeatures::ARM64_ATOMICS));
        TESTS_ASSERT(!cProcessorFeatures::isSupported(cProcessorFeatures::ARM64_RCPC));
        TESTS_ASSERT(!cProcessorFeatures::isSupported(cProcessorFeatures::ARM64_FP16));
#endif
#if !defined(PF_TEST_X86_HOST)
        TESTS_ASSERT(!cProcessorFeatures::isSupported(cProcessorFeatures::X86_SSE41));
        TESTS_ASSERT(!cProcessorFeatures::isSupported(cProcessorFeatures::X86_FMA3));
        TESTS_ASSERT(!cProcessorFeatures::isSupported(cProcessorFeatures::X86_POPCNT));
#endif
    }

    // Values outside the enumeration report false
    void test_outOfRange()
    {
        TESTS_ASSERT(!cProcessorFeatures::isSupported((cProcessorFeatures::Feature)PF_TEST_FEATURE_COUNT));
        TESTS_ASSERT(!cProcessorFeatures::isSupported((cProcessorFeatures::Feature)1000));
        TESTS_ASSERT(!cProcessorFeatures::isSupported((cProcessorFeatures::Feature)-1));
    }

    // Print the values of this host, so a run records what was detected
    void test_print()
    {
#if defined(PF_TEST_ARM64_HOST)
        cout << "ARM64_ATOMICS: " << (cProcessorFeatures::isSupported(cProcessorFeatures::ARM64_ATOMICS) ? "yes" : "no") << endl;
        cout << "ARM64_RCPC: " << (cProcessorFeatures::isSupported(cProcessorFeatures::ARM64_RCPC) ? "yes" : "no") << endl;
        cout << "ARM64_FP16: " << (cProcessorFeatures::isSupported(cProcessorFeatures::ARM64_FP16) ? "yes" : "no") << endl;
#endif
#if defined(PF_TEST_X86_HOST)
        cout << "X86_SSE41: " << (cProcessorFeatures::isSupported(cProcessorFeatures::X86_SSE41) ? "yes" : "no") << endl;
        cout << "X86_FMA3: " << (cProcessorFeatures::isSupported(cProcessorFeatures::X86_FMA3) ? "yes" : "no") << endl;
        cout << "X86_POPCNT: " << (cProcessorFeatures::isSupported(cProcessorFeatures::X86_POPCNT) ? "yes" : "no") << endl;
#endif
    }

    // SSE4.1, FMA3 and POPCNT agree with the first flags line of /proc/cpuinfo
    void test_cpuinfo()
    {
#if defined(__linux__) && defined(PF_TEST_X86_HOST)
        FILE* f = fopen("/proc/cpuinfo", "r");
        if (f == NULL)
        {
            cout << "SKIP: /proc/cpuinfo is not readable" << endl;
            return;
        }
        static char line[32768];
        bool found = false;
        while (!found && fgets(line, sizeof(line), f) != NULL)
        {
            if (strncmp(line, "flags", 5) == 0)
                found = true;
        }
        fclose(f);
        if (!found)
        {
            cout << "SKIP: /proc/cpuinfo has no flags line" << endl;
            return;
        }
        checkCpuinfoFlag(line, "sse4_1", cProcessorFeatures::X86_SSE41);
        checkCpuinfoFlag(line, "fma", cProcessorFeatures::X86_FMA3);
        checkCpuinfoFlag(line, "popcnt", cProcessorFeatures::X86_POPCNT);
#else
        cout << "SKIP: /proc/cpuinfo cross-check needs Linux on x86" << endl;
#endif
    }

    // Perform the test
    virtual void test()
    {
        test_consistency();
        test_architecture();
        test_outOfRange();
        test_print();
        test_cpuinfo();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestProcessorFeatures g_globalTestProcessorFeatures;
