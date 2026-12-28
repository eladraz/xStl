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
// For this files, the WIN32 or the _WIN32_WCE macro must be defined.
// Only Windows operating system or Windows CE can compile with this API
#if defined(WIN32) || defined(_WIN32_WCE)

/*
 * winProcessorFeatures.cpp
 *
 * Windows implementation of cProcessorFeatures. ARM64 atomics come from
 * IsProcessorFeaturePresent (atomics and RCPC); x86 features come from CPUID
 * leaf 1. Windows has no API for the ARM64 FP16 feature, so it reports false.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"

#include <windows.h>

#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
    #include <intrin.h>
#elif defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
    #include <cpuid.h>
#endif

#if defined(_M_ARM64)
    // Feature number of the ARMv8.1 atomic instructions for
    // IsProcessorFeaturePresent, as in winnt.h. Defined here for SDKs that
    // predate it.
    #ifndef PF_ARM_V81_ATOMIC_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V81_ATOMIC_INSTRUCTIONS_AVAILABLE 34
    #endif
    // The same for the ARMv8.3 load-acquire (RCPC) instructions
    #ifndef PF_ARM_V83_LRCPC_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V83_LRCPC_INSTRUCTIONS_AVAILABLE 45
    #endif
#endif

namespace {

// Number of entries of cProcessorFeatures::Feature. ARM64_ATOMICS is the first
// value and X86_POPCNT the last one.
const int FEATURE_COUNT = cProcessorFeatures::X86_POPCNT + 1;

// Reads CPUID leaf 1 ECX. Returns false if the processor has no CPUID.
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
bool readCpuidLeaf1Ecx(unsigned int& ecx)
{
    int regs[4] = { 0, 0, 0, 0 };
    __cpuid(regs, 1);
    ecx = (unsigned int)regs[2];
    return true;
}
#elif defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
bool readCpuidLeaf1Ecx(unsigned int& ecx)
{
    unsigned int eax = 0, ebx = 0, edx = 0;
    if (__get_cpuid(1, &eax, &ebx, &ecx, &edx) == 0)
        return false;
    return true;
}
#endif

#if (defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))) || \
    (defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__)))
// True when the operating system saves the AVX state (OSXSAVE in CPUID leaf 1
// ECX, and XCR0 enabling the SSE and AVX state). The VEX encoded instructions
// of FMA3 fault without it, whatever CPUID reports.
bool operatingSystemSavesAvx(unsigned int ecx)
{
    if ((ecx & (1u << 27)) == 0)
        return false;
#if defined(_MSC_VER)
    return (((unsigned int)_xgetbv(0)) & 6u) == 6u;
#else
    unsigned int low = 0, high = 0;
    __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
    return (low & 6u) == 6u;
#endif
}
#endif

// Detects one feature on the host. Features of another architecture, and
// features this file does not know how to detect, are false.
bool detectFeature(cProcessorFeatures::Feature feature)
{
    switch (feature)
    {
#if defined(_M_ARM64)
    case cProcessorFeatures::ARM64_ATOMICS:
        return IsProcessorFeaturePresent(PF_ARM_V81_ATOMIC_INSTRUCTIONS_AVAILABLE) != FALSE;
    case cProcessorFeatures::ARM64_RCPC:
        return IsProcessorFeaturePresent(PF_ARM_V83_LRCPC_INSTRUCTIONS_AVAILABLE) != FALSE;
#endif

#if (defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))) || \
    (defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__)))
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
        // ARM64_FP16 has no Windows API, so it is false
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

#endif // WIN32
