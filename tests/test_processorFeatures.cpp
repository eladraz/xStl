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
 *  - the architecture of the build matches the compiler predefined macros;
 *  - repeated queries of every feature agree;
 *  - a feature of another architecture is never reported;
 *  - the names are unique, non-NULL, and start with their architecture;
 *  - the enumeration returns every feature once, and nothing after it;
 *  - the implications between features hold (AVX2 implies AVX, ...);
 *  - the vector lengths agree with the SVE and RISC-V V features;
 *  - values outside the enumeration report false;
 *  - the x86 features agree with the flags of /proc/cpuinfo (Linux only, and
 *    skipped if the file is not readable).
 * The host architecture and the detected feature names are printed, so every
 * run records what was detected.
 */

// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#include <string.h>
#if defined(__linux__)
    #include <stdio.h>
#endif

#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"
#include "xStl/stream/ioStream.h"
#include "tests.h"

typedef cProcessorFeatures PF;

// Architecture of the host this test is built for, as the compiler predefines it
#if defined(__x86_64__) || defined(_M_X64)
    #define PF_TEST_EXPECTED_ARCH PF::ARCH_X86_64
#elif defined(__i386__) || defined(_M_IX86)
    #define PF_TEST_EXPECTED_ARCH PF::ARCH_X86
#elif defined(__aarch64__) || defined(_M_ARM64)
    #define PF_TEST_EXPECTED_ARCH PF::ARCH_ARM64
#elif defined(__arm__) || defined(_M_ARM)
    #define PF_TEST_EXPECTED_ARCH PF::ARCH_ARM32
#elif defined(__riscv) && __riscv_xlen == 64
    #define PF_TEST_EXPECTED_ARCH PF::ARCH_RISCV64
#elif defined(__riscv)
    #define PF_TEST_EXPECTED_ARCH PF::ARCH_RISCV32
#else
    #define PF_TEST_EXPECTED_ARCH PF::ARCH_UNKNOWN
#endif

// Architecture families: x86 covers the 32 and 64 bit forms, RISC-V likewise
static PF::Architecture familyOf(PF::Architecture architecture)
{
    switch (architecture)
    {
    case PF::ARCH_X86:
    case PF::ARCH_X86_64:
        return PF::ARCH_X86;
    case PF::ARCH_RISCV32:
    case PF::ARCH_RISCV64:
        return PF::ARCH_RISCV64;
    default:
        return architecture;
    }
}

// True if both architectures are known and in the same family
static bool sameFamily(PF::Architecture a, PF::Architecture b)
{
    return familyOf(a) != PF::ARCH_UNKNOWN && familyOf(a) == familyOf(b);
}

// The name prefix of an architecture family
static const char* prefixOf(PF::Architecture architecture)
{
    switch (familyOf(architecture))
    {
    case PF::ARCH_X86: return "x86.";
    case PF::ARCH_ARM32: return "arm32.";
    case PF::ARCH_ARM64: return "arm64.";
    case PF::ARCH_RISCV64: return "riscv.";
    default: return NULL;
    }
}

// The short name of an architecture, for the host line
static const char* archName(PF::Architecture architecture)
{
    switch (architecture)
    {
    case PF::ARCH_X86: return "x86";
    case PF::ARCH_X86_64: return "x86_64";
    case PF::ARCH_ARM32: return "arm32";
    case PF::ARCH_ARM64: return "arm64";
    case PF::ARCH_RISCV32: return "riscv32";
    case PF::ARCH_RISCV64: return "riscv64";
    default: return "unknown";
    }
}

class cTestProcessorFeatures : public cTestObject {
public:
#if defined(__linux__) && (defined(__i386__) || defined(__x86_64__))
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
    void checkCpuinfoFlag(const char* line, const char* flag, PF::Feature feature)
    {
        bool expected = lineHasFlag(line, flag);
        bool actual = PF::isSupported(feature);
        if (expected != actual)
        {
            cout << "cProcessorFeatures disagrees with /proc/cpuinfo flag '" << flag << "'" << endl;
        }
        TESTS_ASSERT_EQUAL(actual, expected);
    }
#endif

    // The architecture of the build is the host architecture
    void test_architecture()
    {
        TESTS_ASSERT_EQUAL(PF::getArchitecture(), PF_TEST_EXPECTED_ARCH);
    }

    // Repeated queries agree, for every feature
    void test_consistency()
    {
        uint count = PF::getFeatureCount();
        for (uint i = 0; i < count; i++)
        {
            PF::Feature feature;
            TESTS_ASSERT(PF::getFeature(i, feature));
            bool first = PF::isSupported(feature);
            for (int round = 0; round < 3; round++)
                TESTS_ASSERT_EQUAL(PF::isSupported(feature), first);
        }
    }

    // A feature of another architecture is never reported
    void test_otherArchitectures()
    {
        PF::Architecture host = PF::getArchitecture();
        uint count = PF::getFeatureCount();
        for (uint i = 0; i < count; i++)
        {
            PF::Feature feature;
            TESTS_ASSERT(PF::getFeature(i, feature));
            if (!sameFamily(PF::getFeatureArchitecture(feature), host))
                TESTS_ASSERT(!PF::isSupported(feature));
        }
    }

    // Names are non-NULL, unique, and start with the prefix of their architecture
    void test_names()
    {
        uint count = PF::getFeatureCount();
        TESTS_ASSERT(count > 0);
        for (uint i = 0; i < count; i++)
        {
            PF::Feature feature;
            TESTS_ASSERT(PF::getFeature(i, feature));
            const char* name = PF::getName(feature);
            TESTS_ASSERT(name != NULL);
            TESTS_ASSERT(strlen(name) > 0);

            PF::Architecture architecture = PF::getFeatureArchitecture(feature);
            const char* prefix = prefixOf(architecture);
            TESTS_ASSERT(prefix != NULL);
            TESTS_ASSERT(strncmp(name, prefix, strlen(prefix)) == 0);

            for (uint j = 0; j < i; j++)
            {
                PF::Feature other;
                TESTS_ASSERT(PF::getFeature(j, other));
                TESTS_ASSERT(strcmp(name, PF::getName(other)) != 0);
            }
        }

        // The index past the enumeration is not a feature
        PF::Feature feature;
        TESTS_ASSERT(!PF::getFeature(count, feature));
        TESTS_ASSERT(PF::getName((PF::Feature)count) == NULL);
        TESTS_ASSERT(PF::getFeatureArchitecture((PF::Feature)count) == PF::ARCH_UNKNOWN);
    }

    // Values outside the enumeration report false
    void test_outOfRange()
    {
        uint count = PF::getFeatureCount();
        TESTS_ASSERT(!PF::isSupported((PF::Feature)count));
        TESTS_ASSERT(!PF::isSupported((PF::Feature)1000));
        TESTS_ASSERT(!PF::isSupported((PF::Feature)-1));
    }

    // One implication: when feature @a a is reported, @a b is reported too
    void checkImplies(PF::Feature a, PF::Feature b)
    {
        if (PF::isSupported(a) && !PF::isSupported(b))
            cout << "cProcessorFeatures reports " << PF::getName(a) << " without " << PF::getName(b) << endl;
        TESTS_ASSERT(!PF::isSupported(a) || PF::isSupported(b));
    }

    // The implications between the features of the host
    void test_implications()
    {
        // x86: the SSE chain, AVX and its extensions, the AVX-512 subsets
        checkImplies(PF::X86_SSE42, PF::X86_SSE41);
        checkImplies(PF::X86_SSE41, PF::X86_SSSE3);
        checkImplies(PF::X86_SSSE3, PF::X86_SSE3);
        checkImplies(PF::X86_SSE3, PF::X86_SSE2);
        checkImplies(PF::X86_AVX, PF::X86_SSE42);
        checkImplies(PF::X86_AVX2, PF::X86_AVX);
        checkImplies(PF::X86_AVX512F, PF::X86_AVX2);
        checkImplies(PF::X86_AVX512CD, PF::X86_AVX512F);
        checkImplies(PF::X86_AVX512BW, PF::X86_AVX512F);
        checkImplies(PF::X86_AVX512DQ, PF::X86_AVX512F);
        checkImplies(PF::X86_AVX512VL, PF::X86_AVX512F);
        checkImplies(PF::X86_FMA3, PF::X86_AVX);
        checkImplies(PF::X86_F16C, PF::X86_AVX);
        checkImplies(PF::X86_AVXVNNI, PF::X86_AVX);

        // ARM64: SVE2 needs SVE, and Advanced SIMD needs the floating-point unit
        checkImplies(PF::ARM64_SVE2, PF::ARM64_SVE);
        checkImplies(PF::ARM64_ASIMD, PF::ARM64_FP);
        checkImplies(PF::ARM64_RCPC2, PF::ARM64_RCPC);

        // RISC-V: the D and Q letters need F and D, and Zfh needs Zfhmin
        checkImplies(PF::RISCV_D, PF::RISCV_F);
        checkImplies(PF::RISCV_Q, PF::RISCV_D);
        checkImplies(PF::RISCV_ZFH, PF::RISCV_ZFHMIN);
        checkImplies(PF::RISCV_ZFA, PF::RISCV_F);
    }

    // The vector lengths agree with the SVE and RISC-V V features
    void test_vectorLengths()
    {
        uint sveBytes = PF::getArm64SveVectorBytes();
        TESTS_ASSERT_EQUAL(PF::isSupported(PF::ARM64_SVE), sveBytes != 0);
        if (sveBytes != 0)
        {
            TESTS_ASSERT(sveBytes >= 16);
            TESTS_ASSERT(sveBytes % 16 == 0);
        }

        uint vectorBytes = PF::getRiscvVectorBytes();
        TESTS_ASSERT_EQUAL(PF::isSupported(PF::RISCV_V), vectorBytes != 0);
        if (vectorBytes != 0)
        {
            // VLEN is a power of two of at least 128 bits
            TESTS_ASSERT(vectorBytes >= 16);
            TESTS_ASSERT((vectorBytes & (vectorBytes - 1)) == 0);
        }
    }

    // Print the architecture and the names of the detected features, so a run
    // records what was detected on this host
    void test_print()
    {
        cout << "host: " << archName(PF::getArchitecture()) << endl;
        uint count = PF::getFeatureCount();
        for (uint i = 0; i < count; i++)
        {
            PF::Feature feature;
            TESTS_ASSERT(PF::getFeature(i, feature));
            if (PF::isSupported(feature))
                cout << PF::getName(feature) << endl;
        }
        if (PF::getArm64SveVectorBytes() != 0)
            cout << "vector bytes arm64.sve: " << PF::getArm64SveVectorBytes() << endl;
        if (PF::getRiscvVectorBytes() != 0)
            cout << "vector bytes riscv.v: " << PF::getRiscvVectorBytes() << endl;
    }

    // The x86 features agree with the first flags line of /proc/cpuinfo
    void test_cpuinfo()
    {
#if defined(__linux__) && (defined(__i386__) || defined(__x86_64__))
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
        checkCpuinfoFlag(line, "sse4_1", PF::X86_SSE41);
        checkCpuinfoFlag(line, "sse4_2", PF::X86_SSE42);
        checkCpuinfoFlag(line, "ssse3", PF::X86_SSSE3);
        checkCpuinfoFlag(line, "pni", PF::X86_SSE3);
        checkCpuinfoFlag(line, "avx", PF::X86_AVX);
        checkCpuinfoFlag(line, "avx2", PF::X86_AVX2);
        checkCpuinfoFlag(line, "fma", PF::X86_FMA3);
        checkCpuinfoFlag(line, "f16c", PF::X86_F16C);
        checkCpuinfoFlag(line, "popcnt", PF::X86_POPCNT);
        checkCpuinfoFlag(line, "bmi1", PF::X86_BMI1);
        checkCpuinfoFlag(line, "bmi2", PF::X86_BMI2);
        checkCpuinfoFlag(line, "abm", PF::X86_LZCNT);
        checkCpuinfoFlag(line, "adx", PF::X86_ADX);
        checkCpuinfoFlag(line, "movbe", PF::X86_MOVBE);
        checkCpuinfoFlag(line, "aes", PF::X86_AES);
        checkCpuinfoFlag(line, "pclmulqdq", PF::X86_PCLMULQDQ);
        checkCpuinfoFlag(line, "sha_ni", PF::X86_SHA);
        checkCpuinfoFlag(line, "vaes", PF::X86_VAES);
        checkCpuinfoFlag(line, "vpclmulqdq", PF::X86_VPCLMULQDQ);
        checkCpuinfoFlag(line, "gfni", PF::X86_GFNI);
        checkCpuinfoFlag(line, "rdrand", PF::X86_RDRAND);
        checkCpuinfoFlag(line, "rdseed", PF::X86_RDSEED);
        checkCpuinfoFlag(line, "cx16", PF::X86_CMPXCHG16B);
        checkCpuinfoFlag(line, "rdtscp", PF::X86_RDTSCP);
        checkCpuinfoFlag(line, "erms", PF::X86_ERMS);
        checkCpuinfoFlag(line, "fsrm", PF::X86_FSRM);
        checkCpuinfoFlag(line, "clflushopt", PF::X86_CLFLUSHOPT);
        checkCpuinfoFlag(line, "clwb", PF::X86_CLWB);
#else
        cout << "SKIP: /proc/cpuinfo cross-check needs Linux on x86" << endl;
#endif
    }

    // Perform the test
    virtual void test()
    {
        test_architecture();
        test_consistency();
        test_otherArchitectures();
        test_names();
        test_outOfRange();
        test_implications();
        test_vectorLengths();
        test_print();
        test_cpuinfo();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestProcessorFeatures g_globalTestProcessorFeatures;
