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
 * unixProcessorFeatures.cpp
 *
 * UNIX implementation of cProcessorFeatures. Linux reads the hardware
 * capability bits from the auxiliary vector (AT_HWCAP), Apple arm64 reads the
 * hw.optional.arm sysctl keys, and x86 reads CPUID leaf 1.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#if defined(__linux__) && defined(__aarch64__)
    #include <sys/auxv.h>
    #include <elf.h>
#endif

#if defined(__APPLE__) && defined(__aarch64__)
    #include <sys/types.h>
    #include <sys/sysctl.h>
#endif

#if defined(__i386__) || defined(__x86_64__)
    #include <cpuid.h>
#endif

#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"

#if defined(__linux__) && defined(__aarch64__)
    // Bit numbers of AT_HWCAP, as in the Linux arm64 uapi header asm/hwcap.h.
    // They are defined here for C libraries whose headers do not have them.
    #ifndef HWCAP_ATOMICS
        #define HWCAP_ATOMICS (1 << 8)
    #endif
    #ifndef HWCAP_FPHP
        #define HWCAP_FPHP (1 << 9)
    #endif
    #ifndef HWCAP_LRCPC
        #define HWCAP_LRCPC (1 << 15)
    #endif
#endif

namespace {

// Number of entries of cProcessorFeatures::Feature. ARM64_ATOMICS is the first
// value and X86_POPCNT the last one.
const int FEATURE_COUNT = cProcessorFeatures::X86_POPCNT + 1;

// Reads an integer sysctl key. Returns false if the key does not exist.
#if defined(__APPLE__) && defined(__aarch64__)
bool readSysctlFlag(const char* name)
{
    int value = 0;
    size_t size = sizeof(value);
    if (sysctlbyname(name, &value, &size, NULL, 0) != 0)
        return false;
    return value != 0;
}
#endif

// Reads CPUID leaf 1 ECX. Returns false if the processor has no CPUID.
#if defined(__i386__) || defined(__x86_64__)
bool readCpuidLeaf1Ecx(unsigned int& ecx)
{
    unsigned int eax = 0, ebx = 0, edx = 0;
    if (__get_cpuid(1, &eax, &ebx, &ecx, &edx) == 0)
        return false;
    return true;
}
#endif

#if defined(__i386__) || defined(__x86_64__)
// True when the operating system saves the AVX state (OSXSAVE in CPUID leaf 1
// ECX, and XCR0 enabling the SSE and AVX state). The VEX encoded instructions
// of FMA3 fault without it, whatever CPUID reports.
bool operatingSystemSavesAvx(unsigned int ecx)
{
    if ((ecx & (1u << 27)) == 0)
        return false;
    unsigned int low = 0, high = 0;
    __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
    return (low & 6u) == 6u;
}
#endif

// Detects one feature on the host. Features of another architecture, and
// features this file does not know how to detect, are false.
bool detectFeature(cProcessorFeatures::Feature feature)
{
    switch (feature)
    {
#if defined(__linux__) && defined(__aarch64__)
    case cProcessorFeatures::ARM64_ATOMICS:
        return (getauxval(AT_HWCAP) & HWCAP_ATOMICS) != 0;
    case cProcessorFeatures::ARM64_RCPC:
        return (getauxval(AT_HWCAP) & HWCAP_LRCPC) != 0;
    case cProcessorFeatures::ARM64_FP16:
        return (getauxval(AT_HWCAP) & HWCAP_FPHP) != 0;
#elif defined(__APPLE__) && defined(__aarch64__)
    case cProcessorFeatures::ARM64_ATOMICS:
        return readSysctlFlag("hw.optional.arm.FEAT_LSE");
    case cProcessorFeatures::ARM64_RCPC:
        return readSysctlFlag("hw.optional.arm.FEAT_LRCPC");
    case cProcessorFeatures::ARM64_FP16:
        return readSysctlFlag("hw.optional.arm.FEAT_FP16");
#endif

#if defined(__i386__) || defined(__x86_64__)
    case cProcessorFeatures::X86_SSE41:
    case cProcessorFeatures::X86_FMA3:
    case cProcessorFeatures::X86_POPCNT:
    {
        unsigned int ecx = 0;
        if (!readCpuidLeaf1Ecx(ecx))
            return false;
        if (feature == cProcessorFeatures::X86_SSE41)
            return (ecx & (1u << 19)) != 0;
        if (feature == cProcessorFeatures::X86_FMA3)
            return ((ecx & (1u << 12)) != 0) && operatingSystemSavesAvx(ecx);
        return (ecx & (1u << 23)) != 0;
    }
#endif

    default:
        return false;
    }
}

// The detected value of every feature, filled once on first use
struct cFeatureTable
{
    cFeatureTable()
    {
        for (int i = 0; i < FEATURE_COUNT; i++)
            m_supported[i] = detectFeature((cProcessorFeatures::Feature)i);
    }

    bool m_supported[FEATURE_COUNT];
};

} // anonymous namespace

bool cProcessorFeatures::isSupported(Feature feature)
{
    // Function-local static: initialised once, thread-safe on C++11 compilers
    static const cFeatureTable table;

    int index = (int)feature;
    if (index < 0 || index >= FEATURE_COUNT)
        return false;
    return table.m_supported[index];
}
