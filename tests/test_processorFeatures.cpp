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
 *    skipped if the file is not readable);
 *  - the profile tables are consistent: names unique, each level includes the
 *    level before it, and an undetectable requirement is never detectable;
 *  - the profile results follow the rules of supports(): NO for another
 *    architecture or a missing requirement, UNKNOWN for an undetectable one,
 *    YES otherwise, and the levels of one architecture are monotone;
 *  - the best profile of each architecture is the highest level that is YES.
 * The host architecture and the detected feature names are printed, so every
 * run records what was detected.
 */

// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#include <string.h>
#if defined(__linux__)
    #include <stdio.h>
    #include <stdlib.h>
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

// The name of a profile result, for the printed output
static const char* supportName(PF::ProfileSupport support)
{
    switch (support)
    {
    case PF::PROFILE_YES: return "yes";
    case PF::PROFILE_UNKNOWN: return "unknown";
    default: return "no";
    }
}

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
#if defined(__linux__) && defined(__riscv) && (__riscv_xlen == 64)
    // The extensions of the "isa" line of /proc/cpuinfo: the single letters
    // of the first token and the underscore separated names after it. The
    // line is lower case, for example rv64imafdch_zicsr_zba_zbb
    static bool isaHas(const char* isa, const char* name)
    {
        size_t length = strlen(name);
        const char* p = isa;
        // Skip the "rv64" prefix
        if (strncmp(p, "rv64", 4) == 0)
            p += 4;
        // A single letter extension is a letter of the first token
        if (length == 1)
        {
            for (; *p != '\0' && *p != '_' && *p != '\n' && *p != '\r'; p++)
                if (*p == name[0])
                    return true;
            return false;
        }
        // A named extension is a whole token between underscores
        while (*p != '\0')
        {
            while (*p == '_')
                p++;
            const char* start = p;
            while (*p != '\0' && *p != '_' && *p != '\n' && *p != '\r')
                p++;
            if ((size_t)(p - start) == length && strncmp(start, name, length) == 0)
                return true;
            if (*p == '\n' || *p == '\r')
                break;
        }
        return false;
    }

    // The number of isa entries compared by checkIsa in this run
    uint m_isaCompared;

    // Compare one feature with the extension of the same name in the isa line
    void checkIsa(const char* isa, const char* name, PF::Feature feature)
    {
        bool expected = isaHas(isa, name);
        bool actual = PF::isSupported(feature);
        m_isaCompared++;
        if (expected != actual)
        {
            cout << "cProcessorFeatures disagrees with the /proc/cpuinfo isa extension '" << name << "'" << endl;
        }
        TESTS_ASSERT_EQUAL(actual, expected);
    }
#endif

    // The architecture of the build is the host architecture
    void test_architecture()
    {
        if (PF::getArchitecture() != PF_TEST_EXPECTED_ARCH)
            cout << "host architecture " << (int)PF::getArchitecture() << " is not the build's" << endl;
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
        // A length is only reported with SVE
        if (sveBytes != 0 && !PF::isSupported(PF::ARM64_SVE))
            cout << "SVE vector length " << sveBytes << " is reported without ARM64_SVE" << endl;
        TESTS_ASSERT(sveBytes == 0 || PF::isSupported(PF::ARM64_SVE));
#if !defined(_WIN32)
        // Linux reads the length from the kernel, so SVE comes with a length. The
        // Windows API has no length: SVE is reported with 0 there (not known).
        if (PF::isSupported(PF::ARM64_SVE) && sveBytes == 0)
            cout << "ARM64_SVE is reported without a vector length" << endl;
        TESTS_ASSERT_EQUAL(PF::isSupported(PF::ARM64_SVE), sveBytes != 0);
#endif
        if (sveBytes != 0)
        {
            TESTS_ASSERT(sveBytes >= 16);
            TESTS_ASSERT(sveBytes % 16 == 0);
        }

        uint vectorBytes = PF::getRiscvVectorBytes();
        if (PF::isSupported(PF::RISCV_V) != (vectorBytes != 0))
            cout << "RISCV_V and its vector length disagree: " << vectorBytes << " bytes" << endl;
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
        checkCpuinfoFlag(line, "fpu", PF::X86_FPU);
        checkCpuinfoFlag(line, "cx8", PF::X86_CX8);
        checkCpuinfoFlag(line, "cmov", PF::X86_CMOV);
        checkCpuinfoFlag(line, "mmx", PF::X86_MMX);
        checkCpuinfoFlag(line, "fxsr", PF::X86_FXSR);
        checkCpuinfoFlag(line, "sse", PF::X86_SSE);
        checkCpuinfoFlag(line, "syscall", PF::X86_SCE);
        checkCpuinfoFlag(line, "lahf_lm", PF::X86_LAHF_SAHF);
#elif defined(__linux__) && defined(__riscv) && (__riscv_xlen == 64)
        m_isaCompared = 0;
        FILE* f = fopen("/proc/cpuinfo", "r");
        if (f == NULL)
        {
            cout << "SKIP: /proc/cpuinfo is not readable" << endl;
            return;
        }
        static char line[4096];
        bool found = false;
        while (!found && fgets(line, sizeof(line), f) != NULL)
        {
            if (strncmp(line, "isa", 3) == 0)
                found = true;
        }
        fclose(f);
        const char* isa = strchr(line, ':');
        if (!found || isa == NULL)
        {
            cout << "SKIP: /proc/cpuinfo has no isa line" << endl;
            return;
        }
        isa++;
        while (*isa == ' ' || *isa == '\t')
            isa++;
        checkIsa(isa, "i", PF::RISCV_I);
        checkIsa(isa, "m", PF::RISCV_M);
        checkIsa(isa, "a", PF::RISCV_A);
        checkIsa(isa, "f", PF::RISCV_F);
        checkIsa(isa, "d", PF::RISCV_D);
        checkIsa(isa, "c", PF::RISCV_C);
        checkIsa(isa, "v", PF::RISCV_V);
        // Under QEMU user mode the isa line is the CPU model of QEMU, not the
        // kernel's word: QEMU lists zbc there, while its riscv_hwprobe does not
        // report it (the single letters above agree). The CI job sets
        // QEMU_LD_PREFIX for qemu-user, which no real host sets, so the named
        // extensions are compared on every real riscv64 host.
        if (getenv("QEMU_LD_PREFIX") != NULL)
        {
            cout << "SKIP: named isa extensions are not compared under QEMU user mode" << endl;
            return;
        }
        checkIsa(isa, "zba", PF::RISCV_ZBA);
        checkIsa(isa, "zbb", PF::RISCV_ZBB);
        checkIsa(isa, "zbc", PF::RISCV_ZBC);
        checkIsa(isa, "zbs", PF::RISCV_ZBS);
        checkIsa(isa, "zicond", PF::RISCV_ZICOND);
        checkIsa(isa, "zfh", PF::RISCV_ZFH);
        checkIsa(isa, "zfhmin", PF::RISCV_ZFHMIN);
        checkIsa(isa, "zfa", PF::RISCV_ZFA);
        checkIsa(isa, "zacas", PF::RISCV_ZACAS);
        cout << "isa line: " << m_isaCompared << " entries compared" << endl;
#else
        cout << "SKIP: /proc/cpuinfo cross-check needs Linux on x86 or riscv64" << endl;
#endif
    }

    // The profile tables: names unique, each requirement a feature of the
    // architecture of its profile, no feature twice, an undetectable requirement
    // never detectable, and each level includes the level before it
    void test_profileTables()
    {
        uint count = PF::getProfileCount();
        TESTS_ASSERT(count > 0);
        for (uint i = 0; i < count; i++)
        {
            PF::Profile profile;
            TESTS_ASSERT(PF::getProfile(i, profile));
            const char* name = PF::profileName(profile);
            TESTS_ASSERT(name != NULL);
            TESTS_ASSERT(strlen(name) > 0);
            for (uint j = 0; j < i; j++)
            {
                PF::Profile other;
                TESTS_ASSERT(PF::getProfile(j, other));
                TESTS_ASSERT(strcmp(name, PF::profileName(other)) != 0);
            }

            PF::Architecture architecture = PF::getProfileArchitecture(profile);
            TESTS_ASSERT(architecture != PF::ARCH_UNKNOWN);
            uint requirements = PF::getProfileRequirementCount(profile);
            TESTS_ASSERT(requirements > 0);
            for (uint k = 0; k < requirements; k++)
            {
                PF::Feature feature;
                bool detectable = false;
                TESTS_ASSERT(PF::getProfileRequirement(profile, k, feature, detectable));
                TESTS_ASSERT(PF::getName(feature) != NULL);
                TESTS_ASSERT(sameFamily(PF::getFeatureArchitecture(feature), architecture));
                if (!detectable)
                    TESTS_ASSERT(!PF::isDetectable(feature));
                for (uint m = 0; m < k; m++)
                {
                    PF::Feature other;
                    bool otherDetectable = false;
                    TESTS_ASSERT(PF::getProfileRequirement(profile, m, other, otherDetectable));
                    TESTS_ASSERT(other != feature);
                }
            }

            // The level before this one, of the same architecture, is included
            if (i > 0)
            {
                PF::Profile previous;
                TESTS_ASSERT(PF::getProfile(i - 1, previous));
                if (PF::getProfileArchitecture(previous) == architecture)
                {
                    uint previousCount = PF::getProfileRequirementCount(previous);
                    for (uint k = 0; k < previousCount; k++)
                    {
                        PF::Feature feature;
                        bool detectable = false;
                        TESTS_ASSERT(PF::getProfileRequirement(previous, k, feature, detectable));
                        // Za64rs replaces Za128rs from RVA22U64, so that one may be dropped
                        if (feature == PF::RISCV_ZA128RS)
                            continue;
                        TESTS_ASSERT(profileIncludes(profile, feature));
                    }
                }
            }
        }

        // The index past the enumeration is not a profile
        PF::Profile profile;
        TESTS_ASSERT(!PF::getProfile(count, profile));
        TESTS_ASSERT(PF::profileName((PF::Profile)count) == NULL);
        TESTS_ASSERT(PF::getProfileRequirementCount((PF::Profile)count) == 0);
        TESTS_ASSERT(PF::getProfileArchitecture((PF::Profile)count) == PF::ARCH_UNKNOWN);
        TESTS_ASSERT(PF::supports((PF::Profile)count) == PF::PROFILE_NO);
    }

    // True if the requirement table of @a profile has @a feature
    static bool profileIncludes(PF::Profile profile, PF::Feature feature)
    {
        uint requirements = PF::getProfileRequirementCount(profile);
        for (uint k = 0; k < requirements; k++)
        {
            PF::Feature other;
            bool detectable = false;
            TESTS_ASSERT(PF::getProfileRequirement(profile, k, other, detectable));
            if (other == feature)
                return true;
        }
        return false;
    }

    // The results follow the rules of supports(), and the levels of one
    // architecture are monotone: a YES level has YES below it, a NO level has NO above it
    void test_profileResults()
    {
        PF::Architecture host = PF::getArchitecture();
        uint count = PF::getProfileCount();
        for (uint i = 0; i < count; i++)
        {
            PF::Profile profile;
            TESTS_ASSERT(PF::getProfile(i, profile));
            PF::ProfileSupport support = PF::supports(profile);
            PF::Architecture architecture = PF::getProfileArchitecture(profile);
            if (architecture != host)
            {
                TESTS_ASSERT_EQUAL(support, PF::PROFILE_NO);
                continue;
            }

            bool missing = false;
            bool unknown = false;
            uint requirements = PF::getProfileRequirementCount(profile);
            for (uint k = 0; k < requirements; k++)
            {
                PF::Feature feature;
                bool detectable = false;
                TESTS_ASSERT(PF::getProfileRequirement(profile, k, feature, detectable));
                PF::Feature condition;
                if (PF::getProfileCondition(profile, k, condition))
                {
                    // A conditional requirement that does not apply is skipped
                    if (!PF::isDetectable(condition))
                    {
                        unknown = true;
                        continue;
                    }
                    if (!PF::isSupported(condition))
                        continue;
                }
                if (!detectable || !PF::isDetectable(feature))
                    unknown = true;
                else if (!PF::isSupported(feature))
                    missing = true;
            }
            PF::ProfileSupport expected = missing ? PF::PROFILE_NO :
                (unknown ? PF::PROFILE_UNKNOWN : PF::PROFILE_YES);
            if (support != expected)
                cout << "profile " << PF::profileName(profile) << ": " << supportName(support)
                     << ", the requirements give " << supportName(expected) << endl;
            TESTS_ASSERT_EQUAL(support, expected);

            for (uint j = 0; j < i; j++)
            {
                PF::Profile lower;
                TESTS_ASSERT(PF::getProfile(j, lower));
                if (PF::getProfileArchitecture(lower) != architecture)
                    continue;
                PF::ProfileSupport below = PF::supports(lower);
                if (support == PF::PROFILE_YES)
                    TESTS_ASSERT_EQUAL(below, PF::PROFILE_YES);
                if (below == PF::PROFILE_NO)
                    TESTS_ASSERT_EQUAL(support, PF::PROFILE_NO);
            }
        }
    }

    // A requirement with no source makes a profile UNKNOWN, never NO: when no
    // detectable requirement is missing, the answer is UNKNOWN or YES
    void test_unknownIsNotNo()
    {
        PF::Architecture host = PF::getArchitecture();
        uint count = PF::getProfileCount();
        for (uint i = 0; i < count; i++)
        {
            PF::Profile profile;
            TESTS_ASSERT(PF::getProfile(i, profile));
            if (PF::getProfileArchitecture(profile) != host)
                continue;
            bool missing = false;
            bool unknown = false;
            uint requirements = PF::getProfileRequirementCount(profile);
            for (uint k = 0; k < requirements; k++)
            {
                PF::Feature feature;
                bool detectable = false;
                TESTS_ASSERT(PF::getProfileRequirement(profile, k, feature, detectable));
                PF::Feature condition;
                if (PF::getProfileCondition(profile, k, condition))
                {
                    if (!PF::isDetectable(condition))
                    {
                        unknown = true;
                        continue;
                    }
                    if (!PF::isSupported(condition))
                        continue;
                }
                if (!detectable || !PF::isDetectable(feature))
                    unknown = true;
                else if (!PF::isSupported(feature))
                    missing = true;
            }
            if (!missing && unknown && PF::supports(profile) != PF::PROFILE_UNKNOWN)
                cout << "profile " << PF::profileName(profile) << " has an unknown requirement but is "
                     << supportName(PF::supports(profile)) << endl;
            if (!missing && !unknown && PF::supports(profile) != PF::PROFILE_YES)
                cout << "profile " << PF::profileName(profile) << " has all requirements but is "
                     << supportName(PF::supports(profile)) << endl;
            if (!missing && unknown)
                TESTS_ASSERT_EQUAL(PF::supports(profile), PF::PROFILE_UNKNOWN);
            if (!missing && !unknown)
                TESTS_ASSERT_EQUAL(PF::supports(profile), PF::PROFILE_YES);
        }
    }

    // The best profile of an architecture is the highest level that is YES
    static void checkBestProfile(PF::Architecture architecture, bool (*getBest)(PF::Profile&))
    {
        bool found = false;
        PF::Profile expected = PF::RVA20U64;
        uint count = PF::getProfileCount();
        for (uint i = 0; i < count; i++)
        {
            PF::Profile profile;
            TESTS_ASSERT(PF::getProfile(i, profile));
            if (PF::getProfileArchitecture(profile) == architecture &&
                PF::supports(profile) == PF::PROFILE_YES)
            {
                expected = profile;
                found = true;
            }
        }

        PF::Profile actual = PF::RVA20U64;
        bool got = getBest(actual);
        if (got != found)
            cout << "best profile of architecture " << (int)architecture << ": found " << found
                 << ", the helper returned " << got << endl;
        TESTS_ASSERT_EQUAL(got, found);
        if (found)
        {
            TESTS_ASSERT_EQUAL(actual, expected);
            TESTS_ASSERT_EQUAL(PF::supports(actual), PF::PROFILE_YES);
        }
    }

    // The best helpers agree with the results of supports()
    void test_bestProfile()
    {
        checkBestProfile(PF::ARCH_RISCV64, &PF::getBestRiscvProfile);
        checkBestProfile(PF::ARCH_X86_64, &PF::getBestX86_64Profile);
        checkBestProfile(PF::ARCH_ARM64, &PF::getBestArm64Profile);
    }

    // Print the profile results and the best levels, so a run records them
    void test_printProfiles()
    {
        uint count = PF::getProfileCount();
        for (uint i = 0; i < count; i++)
        {
            PF::Profile profile;
            TESTS_ASSERT(PF::getProfile(i, profile));
            cout << "profile " << PF::profileName(profile) << ": " << supportName(PF::supports(profile)) << endl;
        }
        PF::Profile best;
        if (PF::getBestRiscvProfile(best))
            cout << "best riscv profile: " << PF::profileName(best) << endl;
        if (PF::getBestX86_64Profile(best))
            cout << "best x86-64 level: " << PF::profileName(best) << endl;
        if (PF::getBestArm64Profile(best))
            cout << "best arm64 level: " << PF::profileName(best) << endl;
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
        test_profileTables();
        test_profileResults();
        test_unknownIsNotNo();
        test_bestProfile();
        test_print();
        test_printProfiles();
        test_cpuinfo();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestProcessorFeatures g_globalTestProcessorFeatures;
