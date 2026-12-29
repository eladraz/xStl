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
    { "arm64.afp", cProcessorFeatures::ARCH_ARM64 },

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
    { "x86.clwb", cProcessorFeatures::ARCH_X86 },

    { "arm64.rdm", cProcessorFeatures::ARCH_ARM64 },
    { "arm64.dit", cProcessorFeatures::ARCH_ARM64 },

    { "riscv.zicsr", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zifencei", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zicbop", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.ziccif", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.ziccrse", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.ziccamoa", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.za128rs", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zicclsm", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zkt", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.za64rs", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zic64b", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvfhmin", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zvkt", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zihintntl", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zimop", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zcmop", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.zcb", cProcessorFeatures::ARCH_RISCV64 },
    { "riscv.supm", cProcessorFeatures::ARCH_RISCV64 },

    { "x86.cmov", cProcessorFeatures::ARCH_X86 },
    { "x86.cx8", cProcessorFeatures::ARCH_X86 },
    { "x86.fpu", cProcessorFeatures::ARCH_X86 },
    { "x86.fxsr", cProcessorFeatures::ARCH_X86 },
    { "x86.mmx", cProcessorFeatures::ARCH_X86 },
    { "x86.sce", cProcessorFeatures::ARCH_X86 },
    { "x86.sse", cProcessorFeatures::ARCH_X86 },
    { "x86.lahf_sahf", cProcessorFeatures::ARCH_X86 },
    { "x86.xsave_avx", cProcessorFeatures::ARCH_X86 },
    { "x86.xsave_avx512", cProcessorFeatures::ARCH_X86 },

    { "arm64.fhm", cProcessorFeatures::ARCH_ARM64 }
};

// Number of features. Checked against the enumeration at compile time: an
// enumerator added without a table entry makes the array size wrong.
const uint FEATURE_COUNT = sizeof(FEATURE_INFO) / sizeof(FEATURE_INFO[0]);
typedef char featureTableMatchesEnumeration[
    (FEATURE_COUNT == (uint)cProcessorFeatures::ARM64_FHM + 1) ? 1 : -1];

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

typedef cProcessorFeatures PF;

/**
 * One requirement of a profile: a feature, and whether it has a user-space
 * source on some platform. A conditional requirement applies only when its
 * condition feature is supported. Entries without the last two fields are
 * unconditional (the omitted fields are zero).
 */
struct cProfileRequirement
{
    PF::Feature m_feature;
    bool m_detectable;
    bool m_conditional;
    PF::Feature m_condition;
};

/** The name, the architecture and the requirement table of one profile. */
struct cProfileInfo
{
    const char* m_name;
    PF::Architecture m_architecture;
    const cProfileRequirement* m_requirements;
    uint m_count;
};

// RISC-V Profiles, riscv-profiles profiles.adoc and rva23-profile.adoc: the
// RVA20U64, RVA22U64 and RVA23U64 profiles in 64 bit user mode. Each profile
// lists its requirements. A requirement with the flag false has no user-space
// source on any platform, so it makes the profile UNKNOWN. RVA22U64 and
// RVA23U64 replace Za128rs with Za64rs, so they do not list Za128rs, and
// Zifencei is not a profile requirement. Zihpm is optional in RVA20U64 and is
// required from RVA22U64; it has no source here.
//
// x86-64 psABI microarchitecture levels, and the AArch64 levels built from the
// mandatory features that user space can detect (ARM Architecture Reference
// Manual, ARMv8.0 to ARMv9.0). Each table lists all its features, and a
// level's table includes the level before it. FHM at ARMv8.4 is conditional on
// FP16, as the architecture makes it mandatory only with FP16.

const cProfileRequirement RVA20U64_REQUIREMENTS[] = {
    { PF::RISCV_I, true },
    { PF::RISCV_M, true },
    { PF::RISCV_A, true },
    { PF::RISCV_F, true },
    { PF::RISCV_D, true },
    { PF::RISCV_C, true },
    { PF::RISCV_ZICSR, true },
    { PF::RISCV_ZICNTR, false },
    { PF::RISCV_ZICCIF, false },
    { PF::RISCV_ZICCRSE, false },
    { PF::RISCV_ZICCAMOA, false },
    { PF::RISCV_ZA128RS, false },
    { PF::RISCV_ZICCLSM, false }
};

const cProfileRequirement RVA22U64_REQUIREMENTS[] = {
    { PF::RISCV_I, true },
    { PF::RISCV_M, true },
    { PF::RISCV_A, true },
    { PF::RISCV_F, true },
    { PF::RISCV_D, true },
    { PF::RISCV_C, true },
    { PF::RISCV_ZICSR, true },
    { PF::RISCV_ZICNTR, false },
    { PF::RISCV_ZICCIF, false },
    { PF::RISCV_ZICCRSE, false },
    { PF::RISCV_ZICCAMOA, false },
    { PF::RISCV_ZICCLSM, false },
    { PF::RISCV_ZBA, true },
    { PF::RISCV_ZBB, true },
    { PF::RISCV_ZBS, true },
    { PF::RISCV_ZICBOM, false },
    { PF::RISCV_ZICBOP, false },
    { PF::RISCV_ZICBOZ, true },
    { PF::RISCV_ZIHINTPAUSE, true },
    { PF::RISCV_ZFHMIN, true },
    { PF::RISCV_ZKT, true },
    { PF::RISCV_ZA64RS, false },
    { PF::RISCV_ZIC64B, false },
    { PF::RISCV_ZIHPM, false }
};

const cProfileRequirement RVA23U64_REQUIREMENTS[] = {
    { PF::RISCV_I, true },
    { PF::RISCV_M, true },
    { PF::RISCV_A, true },
    { PF::RISCV_F, true },
    { PF::RISCV_D, true },
    { PF::RISCV_C, true },
    { PF::RISCV_ZICSR, true },
    { PF::RISCV_ZICNTR, false },
    { PF::RISCV_ZICCIF, false },
    { PF::RISCV_ZICCRSE, false },
    { PF::RISCV_ZICCAMOA, false },
    { PF::RISCV_ZICCLSM, false },
    { PF::RISCV_ZBA, true },
    { PF::RISCV_ZBB, true },
    { PF::RISCV_ZBS, true },
    { PF::RISCV_ZICBOM, false },
    { PF::RISCV_ZICBOP, false },
    { PF::RISCV_ZICBOZ, true },
    { PF::RISCV_ZIHINTPAUSE, true },
    { PF::RISCV_ZFHMIN, true },
    { PF::RISCV_ZKT, true },
    { PF::RISCV_ZA64RS, false },
    { PF::RISCV_ZIC64B, false },
    { PF::RISCV_ZIHPM, false },
    { PF::RISCV_V, true },
    { PF::RISCV_ZVFHMIN, true },
    { PF::RISCV_ZVBB, true },
    { PF::RISCV_ZVKT, true },
    { PF::RISCV_ZIHINTNTL, true },
    { PF::RISCV_ZICOND, true },
    { PF::RISCV_ZIMOP, false },
    { PF::RISCV_ZCMOP, false },
    { PF::RISCV_ZCB, false },
    { PF::RISCV_ZFA, true },
    { PF::RISCV_ZAWRS, false },
    { PF::RISCV_SUPM, false }
};

const cProfileRequirement X86_64_V1_REQUIREMENTS[] = {
    { PF::X86_CMOV, true },
    { PF::X86_CX8, true },
    { PF::X86_FPU, true },
    { PF::X86_FXSR, true },
    { PF::X86_MMX, true },
    { PF::X86_SCE, true },
    { PF::X86_SSE, true },
    { PF::X86_SSE2, true }
};

const cProfileRequirement X86_64_V2_REQUIREMENTS[] = {
    { PF::X86_CMOV, true },
    { PF::X86_CX8, true },
    { PF::X86_FPU, true },
    { PF::X86_FXSR, true },
    { PF::X86_MMX, true },
    { PF::X86_SCE, true },
    { PF::X86_SSE, true },
    { PF::X86_SSE2, true },
    { PF::X86_CMPXCHG16B, true },
    { PF::X86_LAHF_SAHF, true },
    { PF::X86_POPCNT, true },
    { PF::X86_SSE3, true },
    { PF::X86_SSE41, true },
    { PF::X86_SSE42, true },
    { PF::X86_SSSE3, true }
};

const cProfileRequirement X86_64_V3_REQUIREMENTS[] = {
    { PF::X86_CMOV, true },
    { PF::X86_CX8, true },
    { PF::X86_FPU, true },
    { PF::X86_FXSR, true },
    { PF::X86_MMX, true },
    { PF::X86_SCE, true },
    { PF::X86_SSE, true },
    { PF::X86_SSE2, true },
    { PF::X86_CMPXCHG16B, true },
    { PF::X86_LAHF_SAHF, true },
    { PF::X86_POPCNT, true },
    { PF::X86_SSE3, true },
    { PF::X86_SSE41, true },
    { PF::X86_SSE42, true },
    { PF::X86_SSSE3, true },
    { PF::X86_AVX, true },
    { PF::X86_AVX2, true },
    { PF::X86_BMI1, true },
    { PF::X86_BMI2, true },
    { PF::X86_F16C, true },
    { PF::X86_FMA3, true },
    { PF::X86_LZCNT, true },
    { PF::X86_MOVBE, true },
    { PF::X86_XSAVE_AVX, true }
};

const cProfileRequirement X86_64_V4_REQUIREMENTS[] = {
    { PF::X86_CMOV, true },
    { PF::X86_CX8, true },
    { PF::X86_FPU, true },
    { PF::X86_FXSR, true },
    { PF::X86_MMX, true },
    { PF::X86_SCE, true },
    { PF::X86_SSE, true },
    { PF::X86_SSE2, true },
    { PF::X86_CMPXCHG16B, true },
    { PF::X86_LAHF_SAHF, true },
    { PF::X86_POPCNT, true },
    { PF::X86_SSE3, true },
    { PF::X86_SSE41, true },
    { PF::X86_SSE42, true },
    { PF::X86_SSSE3, true },
    { PF::X86_AVX, true },
    { PF::X86_AVX2, true },
    { PF::X86_BMI1, true },
    { PF::X86_BMI2, true },
    { PF::X86_F16C, true },
    { PF::X86_FMA3, true },
    { PF::X86_LZCNT, true },
    { PF::X86_MOVBE, true },
    { PF::X86_XSAVE_AVX, true },
    { PF::X86_AVX512F, true },
    { PF::X86_AVX512BW, true },
    { PF::X86_AVX512CD, true },
    { PF::X86_AVX512DQ, true },
    { PF::X86_AVX512VL, true },
    { PF::X86_XSAVE_AVX512, true }
};

const cProfileRequirement ARMV8_0_REQUIREMENTS[] = {
    { PF::ARM64_FP, true },
    { PF::ARM64_ASIMD, true }
};

const cProfileRequirement ARMV8_1_REQUIREMENTS[] = {
    { PF::ARM64_FP, true },
    { PF::ARM64_ASIMD, true },
    { PF::ARM64_ATOMICS, true },
    { PF::ARM64_RDM, true },
    { PF::ARM64_CRC32, true }
};

const cProfileRequirement ARMV8_2_REQUIREMENTS[] = {
    { PF::ARM64_FP, true },
    { PF::ARM64_ASIMD, true },
    { PF::ARM64_ATOMICS, true },
    { PF::ARM64_RDM, true },
    { PF::ARM64_CRC32, true },
    { PF::ARM64_DCPOP, true }
};

const cProfileRequirement ARMV8_3_REQUIREMENTS[] = {
    { PF::ARM64_FP, true },
    { PF::ARM64_ASIMD, true },
    { PF::ARM64_ATOMICS, true },
    { PF::ARM64_RDM, true },
    { PF::ARM64_CRC32, true },
    { PF::ARM64_DCPOP, true },
    { PF::ARM64_JSCVT, true },
    { PF::ARM64_FCMA, true },
    { PF::ARM64_RCPC, true }
};

const cProfileRequirement ARMV8_4_REQUIREMENTS[] = {
    { PF::ARM64_FP, true },
    { PF::ARM64_ASIMD, true },
    { PF::ARM64_ATOMICS, true },
    { PF::ARM64_RDM, true },
    { PF::ARM64_CRC32, true },
    { PF::ARM64_DCPOP, true },
    { PF::ARM64_JSCVT, true },
    { PF::ARM64_FCMA, true },
    { PF::ARM64_RCPC, true },
    { PF::ARM64_DIT, true },
    { PF::ARM64_FLAGM, true },
    { PF::ARM64_RCPC2, true },
    { PF::ARM64_LSE2, true },
    { PF::ARM64_DOTPROD, true },
    { PF::ARM64_FHM, true, true, PF::ARM64_FP16 }
};

const cProfileRequirement ARMV8_5_REQUIREMENTS[] = {
    { PF::ARM64_FP, true },
    { PF::ARM64_ASIMD, true },
    { PF::ARM64_ATOMICS, true },
    { PF::ARM64_RDM, true },
    { PF::ARM64_CRC32, true },
    { PF::ARM64_DCPOP, true },
    { PF::ARM64_JSCVT, true },
    { PF::ARM64_FCMA, true },
    { PF::ARM64_RCPC, true },
    { PF::ARM64_DIT, true },
    { PF::ARM64_FLAGM, true },
    { PF::ARM64_RCPC2, true },
    { PF::ARM64_LSE2, true },
    { PF::ARM64_DOTPROD, true },
    { PF::ARM64_FHM, true, true, PF::ARM64_FP16 },
    { PF::ARM64_FRINTTS, true },
    { PF::ARM64_FLAGM2, true },
    { PF::ARM64_SB, true },
    { PF::ARM64_BTI, true },
    { PF::ARM64_DPB2, true }
};

const cProfileRequirement ARMV9_0_REQUIREMENTS[] = {
    { PF::ARM64_FP, true },
    { PF::ARM64_ASIMD, true },
    { PF::ARM64_ATOMICS, true },
    { PF::ARM64_RDM, true },
    { PF::ARM64_CRC32, true },
    { PF::ARM64_DCPOP, true },
    { PF::ARM64_JSCVT, true },
    { PF::ARM64_FCMA, true },
    { PF::ARM64_RCPC, true },
    { PF::ARM64_DIT, true },
    { PF::ARM64_FLAGM, true },
    { PF::ARM64_RCPC2, true },
    { PF::ARM64_LSE2, true },
    { PF::ARM64_DOTPROD, true },
    { PF::ARM64_FHM, true, true, PF::ARM64_FP16 },
    { PF::ARM64_FRINTTS, true },
    { PF::ARM64_FLAGM2, true },
    { PF::ARM64_SB, true },
    { PF::ARM64_BTI, true },
    { PF::ARM64_DPB2, true },
    { PF::ARM64_SVE, true },
    { PF::ARM64_SVE2, true }
};

// Indexed by cProcessorFeatures::Profile: the order must match the enumeration
const cProfileInfo PROFILE_INFO[] = {
    { "RVA20U64", PF::ARCH_RISCV64, RVA20U64_REQUIREMENTS, (sizeof(RVA20U64_REQUIREMENTS) / sizeof(RVA20U64_REQUIREMENTS[0])) },
    { "RVA22U64", PF::ARCH_RISCV64, RVA22U64_REQUIREMENTS, (sizeof(RVA22U64_REQUIREMENTS) / sizeof(RVA22U64_REQUIREMENTS[0])) },
    { "RVA23U64", PF::ARCH_RISCV64, RVA23U64_REQUIREMENTS, (sizeof(RVA23U64_REQUIREMENTS) / sizeof(RVA23U64_REQUIREMENTS[0])) },
    { "x86-64-v1", PF::ARCH_X86_64, X86_64_V1_REQUIREMENTS, (sizeof(X86_64_V1_REQUIREMENTS) / sizeof(X86_64_V1_REQUIREMENTS[0])) },
    { "x86-64-v2", PF::ARCH_X86_64, X86_64_V2_REQUIREMENTS, (sizeof(X86_64_V2_REQUIREMENTS) / sizeof(X86_64_V2_REQUIREMENTS[0])) },
    { "x86-64-v3", PF::ARCH_X86_64, X86_64_V3_REQUIREMENTS, (sizeof(X86_64_V3_REQUIREMENTS) / sizeof(X86_64_V3_REQUIREMENTS[0])) },
    { "x86-64-v4", PF::ARCH_X86_64, X86_64_V4_REQUIREMENTS, (sizeof(X86_64_V4_REQUIREMENTS) / sizeof(X86_64_V4_REQUIREMENTS[0])) },
    { "armv8.0", PF::ARCH_ARM64, ARMV8_0_REQUIREMENTS, (sizeof(ARMV8_0_REQUIREMENTS) / sizeof(ARMV8_0_REQUIREMENTS[0])) },
    { "armv8.1", PF::ARCH_ARM64, ARMV8_1_REQUIREMENTS, (sizeof(ARMV8_1_REQUIREMENTS) / sizeof(ARMV8_1_REQUIREMENTS[0])) },
    { "armv8.2", PF::ARCH_ARM64, ARMV8_2_REQUIREMENTS, (sizeof(ARMV8_2_REQUIREMENTS) / sizeof(ARMV8_2_REQUIREMENTS[0])) },
    { "armv8.3", PF::ARCH_ARM64, ARMV8_3_REQUIREMENTS, (sizeof(ARMV8_3_REQUIREMENTS) / sizeof(ARMV8_3_REQUIREMENTS[0])) },
    { "armv8.4", PF::ARCH_ARM64, ARMV8_4_REQUIREMENTS, (sizeof(ARMV8_4_REQUIREMENTS) / sizeof(ARMV8_4_REQUIREMENTS[0])) },
    { "armv8.5", PF::ARCH_ARM64, ARMV8_5_REQUIREMENTS, (sizeof(ARMV8_5_REQUIREMENTS) / sizeof(ARMV8_5_REQUIREMENTS[0])) },
    { "armv9.0", PF::ARCH_ARM64, ARMV9_0_REQUIREMENTS, (sizeof(ARMV9_0_REQUIREMENTS) / sizeof(ARMV9_0_REQUIREMENTS[0])) }
};

const uint PROFILE_COUNT = (sizeof(PROFILE_INFO) / sizeof(PROFILE_INFO[0]));
typedef char profileTableMatchesEnumeration[
    (PROFILE_COUNT == (uint)cProcessorFeatures::ARMV9_0 + 1) ? 1 : -1];

// The table of a profile, or NULL for an unknown value
const cProfileInfo* getProfileInfo(cProcessorFeatures::Profile profile)
{
    if ((int)profile < 0 || (uint)profile >= PROFILE_COUNT)
        return NULL;
    return &PROFILE_INFO[(uint)profile];
}

// The best profile of an architecture: the last one that is YES, because the
// levels are in increasing order
bool getBestProfileOf(cProcessorFeatures::Architecture architecture, cProcessorFeatures::Profile& profile)
{
    bool found = false;
    for (uint i = 0; i < PROFILE_COUNT; i++)
    {
        cProcessorFeatures::Profile candidate = (cProcessorFeatures::Profile)i;
        if (PROFILE_INFO[i].m_architecture != architecture)
            continue;
        if (cProcessorFeatures::supports(candidate) == cProcessorFeatures::PROFILE_YES)
        {
            profile = candidate;
            found = true;
        }
    }
    return found;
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

bool cProcessorFeatures::isDetectable(Feature feature)
{
    if (!isValidFeature(feature))
        return false;
    return getHostDetection().isKnown(feature);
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

uint cProcessorFeatures::getProfileCount()
{
    return PROFILE_COUNT;
}

bool cProcessorFeatures::getProfile(uint index, Profile& profile)
{
    if (index >= PROFILE_COUNT)
        return false;
    profile = (Profile)index;
    return true;
}

const char* cProcessorFeatures::profileName(Profile profile)
{
    const cProfileInfo* info = getProfileInfo(profile);
    return info == NULL ? NULL : info->m_name;
}

cProcessorFeatures::Architecture cProcessorFeatures::getProfileArchitecture(Profile profile)
{
    const cProfileInfo* info = getProfileInfo(profile);
    return info == NULL ? ARCH_UNKNOWN : info->m_architecture;
}

uint cProcessorFeatures::getProfileRequirementCount(Profile profile)
{
    const cProfileInfo* info = getProfileInfo(profile);
    return info == NULL ? 0 : info->m_count;
}

bool cProcessorFeatures::getProfileRequirement(Profile profile, uint index, Feature& feature, bool& detectable)
{
    const cProfileInfo* info = getProfileInfo(profile);
    if (info == NULL || index >= info->m_count)
        return false;
    feature = info->m_requirements[index].m_feature;
    detectable = info->m_requirements[index].m_detectable;
    return true;
}

bool cProcessorFeatures::getProfileCondition(Profile profile, uint index, Feature& condition)
{
    const cProfileInfo* info = getProfileInfo(profile);
    if (info == NULL || index >= info->m_count || !info->m_requirements[index].m_conditional)
        return false;
    condition = info->m_requirements[index].m_condition;
    return true;
}

cProcessorFeatures::ProfileSupport cProcessorFeatures::supports(Profile profile)
{
    const cProfileInfo* info = getProfileInfo(profile);
    if (info == NULL || info->m_architecture != getArchitecture())
        return PROFILE_NO;

    // A missing feature makes the profile NO, whatever the other requirements
    // say. Otherwise a requirement that cannot be detected makes it UNKNOWN.
    bool unknown = false;
    for (uint i = 0; i < info->m_count; i++)
    {
        const cProfileRequirement& requirement = info->m_requirements[i];
        if (requirement.m_conditional)
        {
            // The requirement applies only when its condition is supported
            if (!isDetectable(requirement.m_condition))
            {
                unknown = true;
                continue;
            }
            if (!isSupported(requirement.m_condition))
                continue;
        }
        if (!requirement.m_detectable || !isDetectable(requirement.m_feature))
        {
            unknown = true;
            continue;
        }
        if (!isSupported(requirement.m_feature))
            return PROFILE_NO;
    }
    return unknown ? PROFILE_UNKNOWN : PROFILE_YES;
}

bool cProcessorFeatures::getBestRiscvProfile(Profile& profile)
{
    return getBestProfileOf(ARCH_RISCV64, profile);
}

bool cProcessorFeatures::getBestX86_64Profile(Profile& profile)
{
    return getBestProfileOf(ARCH_X86_64, profile);
}

bool cProcessorFeatures::getBestArm64Profile(Profile& profile)
{
    return getBestProfileOf(ARCH_ARM64, profile);
}
