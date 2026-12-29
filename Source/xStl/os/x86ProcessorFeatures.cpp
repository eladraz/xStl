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
 * x86ProcessorFeatures.cpp
 *
 * The x86 and x86-64 detection of cProcessorFeatures, shared by every
 * platform. CPUID and XGETBV are read with the compiler intrinsics of GCC,
 * Clang and MSVC. The file is empty on other architectures.
 *
 * The bit positions are those of the Intel 64 and IA-32 Architectures
 * Software Developer's Manual (CPUID leaves 1, 7.0, 7.1, 0x80000001 and
 * 0x80000007) and of the XCR0 register.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/xStlPrecompiled.h"
// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
    #include <intrin.h>
#elif defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
    #include <cpuid.h>
#endif

#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"
#include "processorFeaturesDetail.h"

#if defined(XSTL_PF_X86_HOST)

namespace {

// True if the processor has the CPUID instruction
bool cpuidSupported()
{
#if defined(_MSC_VER)
    // Every x64 processor and every x86 processor since the Pentium has CPUID
    return true;
#else
    return __get_cpuid_max(0, NULL) != 0;
#endif
}

// Executes CPUID with a leaf and a sub-leaf, and returns EAX, EBX, ECX, EDX
void cpuid(unsigned int leaf, unsigned int subLeaf, unsigned int regs[4])
{
#if defined(_MSC_VER)
    int values[4] = { 0, 0, 0, 0 };
    __cpuidex(values, (int)leaf, (int)subLeaf);
    for (int i = 0; i < 4; i++)
        regs[i] = (unsigned int)values[i];
#else
    __cpuid_count(leaf, subLeaf, regs[0], regs[1], regs[2], regs[3]);
#endif
}

// Reads XCR0, the mask of the register state the operating system saves.
// Only valid when CPUID.1:ECX bit 27 (OSXSAVE) is set.
unsigned long long readXcr0()
{
#if defined(_MSC_VER)
    return (unsigned long long)_xgetbv(0);
#else
    unsigned int low = 0, high = 0;
    __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
    return ((unsigned long long)high << 32) | low;
#endif
}

// XCR0 bits: 1 = SSE state, 2 = AVX (YMM upper halves), 5 = opmask,
// 6 = ZMM upper halves, 7 = ZMM registers 16 to 31.
const unsigned long long XCR0_AVX_STATE = (1ULL << 1) | (1ULL << 2);
const unsigned long long XCR0_AVX512_STATE = XCR0_AVX_STATE | (1ULL << 5) |
    (1ULL << 6) | (1ULL << 7);

// Bit @a bitNumber of a register value
bool bit(unsigned int value, unsigned int bitNumber)
{
    return ((value >> bitNumber) & 1u) != 0;
}

} // anonymous namespace

void detectX86ProcessorFeatures(cProcessorDetection& detection)
{
    typedef cProcessorFeatures F;

    if (!cpuidSupported())
        return;

    unsigned int regs[4] = { 0, 0, 0, 0 };
    cpuid(0, 0, regs);
    const unsigned int maxLeaf = regs[0];
    cpuid(0x80000000u, 0, regs);
    const unsigned int maxExtLeaf = regs[0];

    // CPUID.1: feature flags in ECX and EDX
    unsigned int leaf1[4] = { 0, 0, 0, 0 };
    cpuid(1, 0, leaf1);
    const unsigned int ecx1 = leaf1[2];
    const unsigned int edx1 = leaf1[3];

    // CPUID.7.0 and CPUID.7.1 (the latter exists when 7.0 EAX is at least 1)
    unsigned int leaf7[4] = { 0, 0, 0, 0 };
    unsigned int leaf71[4] = { 0, 0, 0, 0 };
    if (maxLeaf >= 7)
    {
        cpuid(7, 0, leaf7);
        if (leaf7[0] >= 1)
            cpuid(7, 1, leaf71);
    }
    const unsigned int ebx7 = leaf7[1];
    const unsigned int ecx7 = leaf7[2];
    const unsigned int edx7 = leaf7[3];
    const unsigned int eax71 = leaf71[0];
    const unsigned int edx71 = leaf71[3];

    // CPUID.80000001h and CPUID.80000007h
    unsigned int ext1[4] = { 0, 0, 0, 0 };
    unsigned int ext7[4] = { 0, 0, 0, 0 };
    if (maxExtLeaf >= 0x80000001u)
        cpuid(0x80000001u, 0, ext1);
    if (maxExtLeaf >= 0x80000007u)
        cpuid(0x80000007u, 0, ext7);

    // The VEX encoded (AVX) instructions fault unless the operating system
    // saves the AVX state, so the features that use it need XCR0 as well.
    // The processor must have OSXSAVE before XGETBV may be executed.
    const bool osxsave = bit(ecx1, 27);
    const unsigned long long xcr0 = osxsave ? readXcr0() : 0;
    const bool avxOs = (xcr0 & XCR0_AVX_STATE) == XCR0_AVX_STATE;
    const bool avx512Os = (xcr0 & XCR0_AVX512_STATE) == XCR0_AVX512_STATE;

    // CPUID.1
    detection.setIf(F::X86_FPU, bit(edx1, 0));
    detection.setIf(F::X86_CX8, bit(edx1, 8));
    detection.setIf(F::X86_CMOV, bit(edx1, 15));
    detection.setIf(F::X86_MMX, bit(edx1, 23));
    detection.setIf(F::X86_FXSR, bit(edx1, 24));
    detection.setIf(F::X86_SSE, bit(edx1, 25));
    detection.setIf(F::X86_SSE2, bit(edx1, 26));
    detection.setIf(F::X86_SSE3, bit(ecx1, 0));
    detection.setIf(F::X86_SSSE3, bit(ecx1, 9));
    detection.setIf(F::X86_SSE41, bit(ecx1, 19));
    detection.setIf(F::X86_SSE42, bit(ecx1, 20));
    detection.setIf(F::X86_FMA3, avxOs && bit(ecx1, 12));
    detection.setIf(F::X86_POPCNT, bit(ecx1, 23));
    detection.setIf(F::X86_AVX, avxOs && bit(ecx1, 28));
    detection.setIf(F::X86_F16C, avxOs && bit(ecx1, 29));
    detection.setIf(F::X86_MOVBE, bit(ecx1, 22));
    detection.setIf(F::X86_PCLMULQDQ, bit(ecx1, 1));
    detection.setIf(F::X86_AES, bit(ecx1, 25));
    detection.setIf(F::X86_CMPXCHG16B, bit(ecx1, 13));
    detection.setIf(F::X86_RDRAND, bit(ecx1, 30));

    // The OS state of XSAVE: OSXSAVE is CPUID.1:ECX bit 27, and XCR0 bits 1
    // and 2 (SSE and AVX state) are the AVX state, bits 5 to 7 the AVX-512 state
    detection.setIf(F::X86_XSAVE_AVX, avxOs);
    detection.setIf(F::X86_XSAVE_AVX512, avx512Os);

    // CPUID.7.0 EBX, ECX and EDX
    detection.setIf(F::X86_BMI1, bit(ebx7, 3));
    detection.setIf(F::X86_AVX2, avxOs && bit(ebx7, 5));
    detection.setIf(F::X86_BMI2, bit(ebx7, 8));
    detection.setIf(F::X86_ERMS, bit(ebx7, 9));
    detection.setIf(F::X86_AVX512F, avx512Os && bit(ebx7, 16));
    detection.setIf(F::X86_AVX512DQ, avx512Os && bit(ebx7, 17));
    detection.setIf(F::X86_RDSEED, bit(ebx7, 18));
    detection.setIf(F::X86_ADX, bit(ebx7, 19));
    detection.setIf(F::X86_CLFLUSHOPT, bit(ebx7, 23));
    detection.setIf(F::X86_CLWB, bit(ebx7, 24));
    detection.setIf(F::X86_SHA, bit(ebx7, 29));
    detection.setIf(F::X86_AVX512CD, avx512Os && bit(ebx7, 28));
    detection.setIf(F::X86_AVX512BW, avx512Os && bit(ebx7, 30));
    detection.setIf(F::X86_AVX512VL, avx512Os && bit(ebx7, 31));
    detection.setIf(F::X86_GFNI, bit(ecx7, 8));
    detection.setIf(F::X86_VAES, bit(ecx7, 9));
    detection.setIf(F::X86_VPCLMULQDQ, bit(ecx7, 10));
    detection.setIf(F::X86_AVX512VNNI, avx512Os && bit(ecx7, 11));
    detection.setIf(F::X86_FSRM, bit(edx7, 4));
    detection.setIf(F::X86_AVX512FP16, avx512Os && bit(edx7, 23));

    // CPUID.7.1 EAX and EDX. AVX10 needs the AVX state for its 256-bit form.
    detection.setIf(F::X86_AVXVNNI, avxOs && bit(eax71, 4));
    detection.setIf(F::X86_AVX512BF16, avx512Os && bit(eax71, 5));
    detection.setIf(F::X86_AVX10, avxOs && bit(edx71, 19));

    // CPUID.80000001h: ECX bit 0 is LAHF-SAHF, ECX bit 5 is LZCNT, EDX bit 11
    // is SYSCALL and SYSRET, and EDX bit 27 is RDTSCP
    detection.setIf(F::X86_LAHF_SAHF, bit(ext1[2], 0));
    detection.setIf(F::X86_LZCNT, bit(ext1[2], 5));
    detection.setIf(F::X86_SCE, bit(ext1[3], 11));
    detection.setIf(F::X86_RDTSCP, bit(ext1[3], 27));

    // CPUID.80000007h: EDX bit 8 is the invariant TSC
    detection.setIf(F::X86_INVARIANT_TSC, bit(ext7[3], 8));
}

#endif // XSTL_PF_X86_HOST
