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
 * processorFeatures.cpp
 *
 * The platform independent part of cProcessorFeatures: the architecture of
 * the build, the feature names and architectures, and the cache of the
 * detected features. The detection itself is in the platform files.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/xStlPrecompiled.h"
#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"
#include "processorFeaturesDetail.h"

namespace {

/** The name and the architecture of one feature. */
struct cFeatureInfo
{
    const char* m_name;
    cProcessorFeatures::Architecture m_architecture;
};

// Indexed by cProcessorFeatures::Feature: the order must match the enumeration
const cFeatureInfo FEATURE_INFO[] = {
    { "arm64.lse", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.rcpc", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.fp16", cProcessorFeatures::ARCH_ARM64 },
    { "x86.sse4.1", cProcessorFeatures::ARCH_X86 },
    { "x86.fma3", cProcessorFeatures::ARCH_X86 },
    { "x86.popcnt", cProcessorFeatures::ARCH_X86 },

    { "arm64.fp", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.asimd", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.dotprod", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.i8mm", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.bf16", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.lse2", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.rcpc2", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.jscvt", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.fcma", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.frintts", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.flagm", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.flagm2", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.aes", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.pmull", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sha1", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sha2", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sha3", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sha512", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sm3", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sm4", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.crc32", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sve", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sve2", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sme", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.bti", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.pauth", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.mte", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.dcpop", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.dpb2", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.rng", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.sb", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.ssbs", cProcessorFeatures::ARCH_ARM64 },

    { "arm32.neon", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.vfpv3", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.vfpv4", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.idiv_arm", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.idiv_thumb", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.crc32", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.aes", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.pmull", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.sha1", cProcessorFeatures::ARCH_ARM32 },
    { "arm32.sha2", cProcessorFeatures::ARCH_ARM32 },

    { "riscv.i", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.m", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.a", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.f", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.d", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.q", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.c", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.v", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zba", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zbb", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zbc", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zbs", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zicond", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zfh", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zfhmin", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zfa", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zicbom", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zicboz", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zicntr", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zihpm", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zihintpause", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zacas", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zawrs", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvbb", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvbc", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvkned", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvknha", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvknhb", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvfh", cProcessorFeatures::ARCH_RISCV64 },

    { "x86.sse2", cProcessorFeatures::ARCH_X86 },
    { "x86.sse3", cProcessorFeatures::ARCH_X86 },
    { "x86.ssse3", cProcessorFeatures::ARCH_X86 },
    { "x86.sse4.2", cProcessorFeatures::ARCH_X86 },
    { "x86.avx", cProcessorFeatures::ARCH_X86 },
    { "x86.avx2", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512f", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512cd", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512bw", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512dq", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512vl", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512vnni", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512bf16", cProcessorFeatures::ARCH_X86 },
    { "x86.avx512fp16", cProcessorFeatures::ARCH_X86 },
    { "x86.avxvnni", cProcessorFeatures::ARCH_X86 },
    { "x86.avx10", cProcessorFeatures::ARCH_X86 },
    { "x86.f16c", cProcessorFeatures::ARCH_X86 },
    { "x86.bmi1", cProcessorFeatures::ARCH_X86 },
    { "x86.bmi2", cProcessorFeatures::ARCH_X86 },
    { "x86.lzcnt", cProcessorFeatures::ARCH_X86 },
    { "x86.adx", cProcessorFeatures::ARCH_X86 },
    { "x86.movbe", cProcessorFeatures::ARCH_X86 },
    { "x86.aes", cProcessorFeatures::ARCH_X86 },
    { "x86.pclmulqdq", cProcessorFeatures::ARCH_X86 },
    { "x86.sha", cProcessorFeatures::ARCH_X86 },
    { "x86.vaes", cProcessorFeatures::ARCH_X86 },
    { "x86.vpclmulqdq", cProcessorFeatures::ARCH_X86 },
    { "x86.gfni", cProcessorFeatures::ARCH_X86 },
    { "x86.rdrand", cProcessorFeatures::ARCH_X86 },
    { "x86.rdseed", cProcessorFeatures::ARCH_X86 },
    { "x86.cmpxchg16b", cProcessorFeatures::ARCH_X86 },
    { "x86.rdtscp", cProcessorFeatures::ARCH_X86 },
    { "x86.invariant_tsc", cProcessorFeatures::ARCH_X86 },
    { "x86.erms", cProcessorFeatures::ARCH_X86 },
    { "x86.fsrm", cProcessorFeatures::ARCH_X86 },
    { "x86.clflushopt", cProcessorFeatures::ARCH_X86 },
    { "x86.clwb", cProcessorFeatures::ARCH_X86 }
};

// Number of features. Checked against the enumeration at compile time: an
// enumerator added without a table entry makes the array size wrong.
const uint FEATURE_COUNT = sizeof(FEATURE_INFO) / sizeof(FEATURE_INFO[0]);
typedef char featureTableMatchesEnumeration[
    (FEATURE_COUNT == (uint)cProcessorFeatures::X86_CLWB + 1) ? 1 : -1];

// Detects the host once and keeps the result. A function-local static is
// initialised once, and it is thread-safe on C++11 compilers.
struct cHostFeatures
{
    cHostFeatures()
    {
        detectHostProcessorFeatures(m_detection);
    }

    cProcessorDetection m_detection;
};

const cProcessorDetection& getHostDetection()
{
    static const cHostFeatures host;
    return host.m_detection;
}

bool isValidFeature(cProcessorFeatures::Feature feature)
{
    return (int)feature >= 0 && (uint)feature < FEATURE_COUNT;
}

} // anonymous namespace

cProcessorFeatures::Architecture cProcessorFeatures::getArchitecture()
{
#if defined(__x86_64__) || defined(_M_X64)
    return ARCH_X86_64;
#elif defined(__i386__) || defined(_M_IX86)
    return ARCH_X86;
#elif defined(__aarch64__) || defined(_M_ARM64)
    return ARCH_ARM64;
#elif defined(__arm__) || defined(_M_ARM)
    return ARCH_ARM32;
#elif defined(__riscv)
    #if __riscv_xlen == 64
    return ARCH_RISCV64;
    #else
    return ARCH_RISCV32;
    #endif
#else
    return ARCH_UNKNOWN;
#endif
}

bool cProcessorFeatures::isSupported(Feature feature)
{
    if (!isValidFeature(feature))
        return false;
    return getHostDetection().test(feature);
}

const char* cProcessorFeatures::getName(Feature feature)
{
    if (!isValidFeature(feature))
        return NULL;
    return FEATURE_INFO[(uint)feature].m_name;
}

cProcessorFeatures::Architecture cProcessorFeatures::getFeatureArchitecture(Feature feature)
{
    if (!isValidFeature(feature))
        return ARCH_UNKNOWN;
    return FEATURE_INFO[(uint)feature].m_architecture;
}

uint cProcessorFeatures::getFeatureCount()
{
    return FEATURE_COUNT;
}

bool cProcessorFeatures::getFeature(uint index, Feature& feature)
{
    if (index >= FEATURE_COUNT)
        return false;
    feature = (Feature)index;
    return true;
}

uint cProcessorFeatures::getArm64SveVectorBytes()
{
    return getHostDetection().m_sveBytes;
}

uint cProcessorFeatures::getRiscvVectorBytes()
{
    return getHostDetection().m_riscvVectorBytes;
}
