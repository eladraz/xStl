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

#ifndef __TBA_STL_OS_PROCESSORFEATURES_H
#define __TBA_STL_OS_PROCESSORFEATURES_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file processorFeatures.h
 * @brief Queries the instruction set extensions of the host processor.
 *
 * @details The answer describes what the processor implements. It does not
 *    say whether the operating system has enabled the register state of an
 *    extension (for example the AVX state of XSAVE), so a caller that needs
 *    such a state must check that separately. The x86 AVX, AVX2, FMA3, F16C
 *    and AVX-512 features are the exception: they report false when the
 *    operating system does not save the state they use.
 *
 *    Features of another architecture always report false: the ARM64 features
 *    are false on x86 hosts and the X86 features are false on ARM64 hosts.
 *    Unknown feature values report false too.
 *
 * @author Elad Raz
 */
#include "xStl/types.h"

/**
 * @brief Static queries of the host instruction set extensions.
 *
 * @details The results are detected once and cached for the life of the
 *    process. The class holds no state; it is only used through its static
 *    methods.
 *
 *    The feature names returned by getName() are stable ASCII identifiers in
 *    the form "architecture.extension", for example "x86.sse4.2",
 *    "arm64.lse" or "riscv.zbb".
 */
class cProcessorFeatures {
public:
    /** The instruction set architectures known to this class. */
    enum Architecture {
        /** The architecture is not one of the known ones. */
        ARCH_UNKNOWN,
        /** 32 bit x86 (IA-32). */
        ARCH_X86,
        /** 64 bit x86 (AMD64, Intel 64). */
        ARCH_X86_64,
        /** 32 bit ARM (ARMv7 and later in AArch32 state). */
        ARCH_ARM32,
        /** 64 bit ARM (AArch64). */
        ARCH_ARM64,
        /** 32 bit RISC-V. */
        ARCH_RISCV32,
        /** 64 bit RISC-V. */
        ARCH_RISCV64
    };

    /**
     * The features that can be queried. The first six values keep their
     * numbers from earlier releases. New features are added at the end, after
     * X86_CLWB, so the existing values keep their numbers.
     */
    enum Feature {
        /** The ARMv8.1 atomic instructions (FEAT_LSE: CAS, LDADD, SWP, ...). */
        ARM64_ATOMICS,
        /** The release-consistent load-acquire instructions (FEAT_LRCPC: LDAPR). */
        ARM64_RCPC,
        /** The half-precision floating-point arithmetic (FEAT_FP16). */
        ARM64_FP16,
        /** The SSE4.1 instructions of x86 (CPUID.1:ECX bit 19). */
        X86_SSE41,
        /** The three-operand fused multiply-add instructions (CPUID.1:ECX bit 12). */
        X86_FMA3,
        /** The POPCNT instruction (CPUID.1:ECX bit 23). */
        X86_POPCNT,

        /** The floating-point instructions of AArch64 (FEAT_FP). */
        ARM64_FP,
        /** The Advanced SIMD (NEON) instructions of AArch64 (FEAT_AdvSIMD). */
        ARM64_ASIMD,
        /** The integer dot product instructions (FEAT_DotProd). */
        ARM64_DOTPROD,
        /** The 8-bit integer matrix multiply instructions (FEAT_I8MM). */
        ARM64_I8MM,
        /** The BFloat16 instructions (FEAT_BF16). */
        ARM64_BF16,
        /** The LSE2 atomicity and ordering guarantees (FEAT_LSE2). */
        ARM64_LSE2,
        /** The RCPC2 load-acquire and store-release with immediate offsets (FEAT_LRCPC2). */
        ARM64_RCPC2,
        /** The JavaScript convert instruction FJCVTZS (FEAT_JSCVT). */
        ARM64_JSCVT,
        /** The complex number instructions FCMLA and FCADD (FEAT_FCMA). */
        ARM64_FCMA,
        /** The FRINT32/FRINT64 rounding instructions (FEAT_FRINTTS). */
        ARM64_FRINTTS,
        /** The flag manipulation instructions CFINV, RMIF, SETF (FEAT_FlagM). */
        ARM64_FLAGM,
        /** The second flag manipulation extension, AXFLAG and XAFLAG (FEAT_FlagM2). */
        ARM64_FLAGM2,
        /** The AES instructions (FEAT_AES). */
        ARM64_AES,
        /** The 64 bit polynomial multiply PMULL and PMULL2 (FEAT_PMULL). */
        ARM64_PMULL,
        /** The SHA1 instructions (FEAT_SHA1). */
        ARM64_SHA1,
        /** The SHA256 instructions (FEAT_SHA256). */
        ARM64_SHA2,
        /** The SHA3 instructions (FEAT_SHA3). */
        ARM64_SHA3,
        /** The SHA512 instructions (FEAT_SHA512). */
        ARM64_SHA512,
        /** The SM3 instructions (FEAT_SM3). */
        ARM64_SM3,
        /** The SM4 instructions (FEAT_SM4). */
        ARM64_SM4,
        /** The CRC32 instructions (FEAT_CRC32). */
        ARM64_CRC32,
        /** The Scalable Vector Extension (FEAT_SVE). See getArm64SveVectorBytes(). */
        ARM64_SVE,
        /** The Scalable Vector Extension 2 (FEAT_SVE2). */
        ARM64_SVE2,
        /** The Scalable Matrix Extension (FEAT_SME). */
        ARM64_SME,
        /** The branch target identification (FEAT_BTI). */
        ARM64_BTI,
        /** The pointer authentication instructions (FEAT_PAuth). */
        ARM64_PAUTH,
        /** The memory tagging extension (FEAT_MTE). */
        ARM64_MTE,
        /** The DC CVAP instruction, data cache clean to the persistence point (FEAT_DPB). */
        ARM64_DCPOP,
        /** The DC CVADP instruction (FEAT_DPB2). */
        ARM64_DPB2,
        /** The random number instructions RNDR and RNDRRS (FEAT_RNG). */
        ARM64_RNG,
        /** The speculation barrier SB instruction (FEAT_SB). */
        ARM64_SB,
        /** The speculative store bypass safe bit, PSTATE.SSBS (FEAT_SSBS). */
        ARM64_SSBS,
        /** The alternate floating-point behaviour, FPCR.AH (FEAT_AFP). */
        ARM64_AFP,

        /** The AArch32 Advanced SIMD (NEON) instructions. */
        ARM32_NEON,
        /** The VFPv3 floating-point unit. */
        ARM32_VFPV3,
        /** The VFPv4 floating-point unit (fused multiply-add). */
        ARM32_VFPV4,
        /** The integer divide instruction in the ARM instruction set. */
        ARM32_IDIV_ARM,
        /** The integer divide instruction in the Thumb instruction set. */
        ARM32_IDIV_THUMB,
        /** The CRC32 instructions of AArch32. */
        ARM32_CRC32,
        /** The AES instructions of AArch32. */
        ARM32_AES,
        /** The 64 bit polynomial multiply of AArch32. */
        ARM32_PMULL,
        /** The SHA1 instructions of AArch32. */
        ARM32_SHA1,
        /** The SHA256 instructions of AArch32. */
        ARM32_SHA2,

        /** The RISC-V base integer instruction set (the I letter). */
        RISCV_I,
        /** The RISC-V integer multiplication and division (the M letter). */
        RISCV_M,
        /** The RISC-V atomic instructions (the A letter). */
        RISCV_A,
        /** The RISC-V single-precision floating-point (the F letter). */
        RISCV_F,
        /** The RISC-V double-precision floating-point (the D letter). */
        RISCV_D,
        /** The RISC-V quad-precision floating-point (the Q letter). */
        RISCV_Q,
        /** The RISC-V compressed instructions (the C letter). */
        RISCV_C,
        /** The RISC-V vector extension (the V letter). See getRiscvVectorBytes(). */
        RISCV_V,
        /** The address generation bit manipulation instructions (Zba). */
        RISCV_ZBA,
        /** The basic bit manipulation instructions (Zbb). */
        RISCV_ZBB,
        /** The carry-less multiplication instructions (Zbc). */
        RISCV_ZBC,
        /** The single-bit instructions (Zbs). */
        RISCV_ZBS,
        /** The conditional integer operations (Zicond). */
        RISCV_ZICOND,
        /** The half-precision floating-point (Zfh). */
        RISCV_ZFH,
        /** The minimal half-precision floating-point (Zfhmin). */
        RISCV_ZFHMIN,
        /** The additional floating-point instructions (Zfa). */
        RISCV_ZFA,
        /** The cache block management instructions (Zicbom). No user-space source: never detectable. */
        RISCV_ZICBOM,
        /** The cache block zero instruction (Zicboz). */
        RISCV_ZICBOZ,
        /** The base counters and timers (Zicntr). No user-space source: never detectable. */
        RISCV_ZICNTR,
        /** The hardware performance counters (Zihpm). No user-space source: never detectable. */
        RISCV_ZIHPM,
        /** The pause hint (Zihintpause). */
        RISCV_ZIHINTPAUSE,
        /** The atomic compare-and-swap instructions (Zacas). */
        RISCV_ZACAS,
        /** The wait-on-reservation-set instructions (Zawrs). No user-space source: never detectable. */
        RISCV_ZAWRS,
        /** The vector basic bit manipulation instructions (Zvbb). */
        RISCV_ZVBB,
        /** The vector carry-less multiplication instructions (Zvbc). */
        RISCV_ZVBC,
        /** The vector AES encryption and decryption instructions (Zvkned). */
        RISCV_ZVKNED,
        /** The vector SHA-2 instructions with 256-bit elements (Zvknha). */
        RISCV_ZVKNHA,
        /** The vector SHA-2 instructions with 256 and 512-bit elements (Zvknhb). */
        RISCV_ZVKNHB,
        /** The vector half-precision floating-point (Zvfh). */
        RISCV_ZVFH,

        /** The SSE2 instructions of x86 (CPUID.1:EDX bit 26). */
        X86_SSE2,
        /** The SSE3 instructions of x86 (CPUID.1:ECX bit 0). */
        X86_SSE3,
        /** The SSSE3 instructions of x86 (CPUID.1:ECX bit 9). */
        X86_SSSE3,
        /** The SSE4.2 instructions of x86 (CPUID.1:ECX bit 20). */
        X86_SSE42,
        /** The AVX instructions (CPUID.1:ECX bit 28); needs the OS-enabled AVX state. */
        X86_AVX,
        /** The AVX2 instructions (CPUID.7.0:EBX bit 5); needs the OS-enabled AVX state. */
        X86_AVX2,
        /** The AVX-512 foundation instructions (CPUID.7.0:EBX bit 16); needs the OS AVX-512 state. */
        X86_AVX512F,
        /** The AVX-512 conflict detection (CPUID.7.0:EBX bit 28); needs the OS AVX-512 state. */
        X86_AVX512CD,
        /** The AVX-512 byte and word instructions (CPUID.7.0:EBX bit 30); needs the OS AVX-512 state. */
        X86_AVX512BW,
        /** The AVX-512 doubleword and quadword instructions (CPUID.7.0:EBX bit 17); needs OS AVX-512. */
        X86_AVX512DQ,
        /** The AVX-512 vector length extensions (CPUID.7.0:EBX bit 31); needs the OS AVX-512 state. */
        X86_AVX512VL,
        /** The AVX-512 vector neural network instructions (CPUID.7.0:ECX bit 11); needs the OS AVX-512 state. */
        X86_AVX512VNNI,
        /** The AVX-512 BFloat16 instructions (CPUID.7.1:EAX bit 5); needs the OS AVX-512 state. */
        X86_AVX512BF16,
        /** The AVX-512 half-precision instructions (CPUID.7.0:EDX bit 23); needs the OS AVX-512 state. */
        X86_AVX512FP16,
        /** The AVX-VNNI instructions (CPUID.7.1:EAX bit 4); needs the OS-enabled AVX state. */
        X86_AVXVNNI,
        /** The AVX10 converged vector instructions (CPUID.7.1:EDX bit 19); needs the OS-enabled AVX state. */
        X86_AVX10,
        /** The half-precision conversion instructions (CPUID.1:ECX bit 29); needs the OS-enabled AVX state. */
        X86_F16C,
        /** The BMI1 bit manipulation instructions (CPUID.7.0:EBX bit 3). */
        X86_BMI1,
        /** The BMI2 bit manipulation instructions (CPUID.7.0:EBX bit 8). */
        X86_BMI2,
        /** The LZCNT instruction (CPUID.80000001h:ECX bit 5). */
        X86_LZCNT,
        /** The ADCX and ADOX instructions (CPUID.7.0:EBX bit 19). */
        X86_ADX,
        /** The MOVBE instruction (CPUID.1:ECX bit 22). */
        X86_MOVBE,
        /** The AES-NI instructions (CPUID.1:ECX bit 25). */
        X86_AES,
        /** The PCLMULQDQ instruction (CPUID.1:ECX bit 1). */
        X86_PCLMULQDQ,
        /** The SHA extensions (CPUID.7.0:EBX bit 29). */
        X86_SHA,
        /** The vector AES instructions (CPUID.7.0:ECX bit 9). */
        X86_VAES,
        /** The vector PCLMULQDQ instruction (CPUID.7.0:ECX bit 10). */
        X86_VPCLMULQDQ,
        /** The Galois field instructions (CPUID.7.0:ECX bit 8). */
        X86_GFNI,
        /** The RDRAND instruction (CPUID.1:ECX bit 30). */
        X86_RDRAND,
        /** The RDSEED instruction (CPUID.7.0:EBX bit 18). */
        X86_RDSEED,
        /** The CMPXCHG16B instruction (CPUID.1:ECX bit 13). */
        X86_CMPXCHG16B,
        /** The RDTSCP instruction (CPUID.80000001h:EDX bit 27). */
        X86_RDTSCP,
        /** The invariant time stamp counter (CPUID.80000007h:EDX bit 8). */
        X86_INVARIANT_TSC,
        /** The enhanced REP MOVSB and STOSB (CPUID.7.0:EBX bit 9). */
        X86_ERMS,
        /** The fast short REP MOV (CPUID.7.0:EDX bit 4). */
        X86_FSRM,
        /** The CLFLUSHOPT instruction (CPUID.7.0:EBX bit 23). */
        X86_CLFLUSHOPT,
        /** The CLWB instruction (CPUID.7.0:EBX bit 24). */
        X86_CLWB,

        /** The ARMv8.1 Advanced SIMD rounding doubling multiply accumulate (FEAT_RDM). */
        ARM64_RDM,
        /** The data independent timing of instructions, PSTATE.DIT (FEAT_DIT). */
        ARM64_DIT,

        /** The control and status register instructions (Zicsr). Detected from riscv_hwprobe base behaviour IMA. */
        RISCV_ZICSR,
        /** The instruction-fetch fence (Zifencei). Detected from riscv_hwprobe base behaviour IMA. */
        RISCV_ZIFENCEI,
        /** The cache block prefetch instructions (Zicbop). No user-space source: never detectable. */
        RISCV_ZICBOP,
        /** Main memory supports instruction fetch atomicity (Ziccif). No user-space source. */
        RISCV_ZICCIF,
        /** Main memory supports LR/SC reservation set sizes (Ziccrse). No user-space source. */
        RISCV_ZICCRSE,
        /** Main memory supports all AMOs (Ziccamoa). No user-space source. */
        RISCV_ZICCAMOA,
        /** Main memory supports a 128-bit reservation set (Za128rs). No user-space source. */
        RISCV_ZA128RS,
        /** Main memory supports misaligned loads and stores (Zicclsm). No user-space source. */
        RISCV_ZICCLSM,
        /** The data independent execution latency (Zkt). Detected with riscv_hwprobe. */
        RISCV_ZKT,
        /** Main memory supports a 64-byte reservation set (Za64rs). No user-space source. */
        RISCV_ZA64RS,
        /** Main memory supports 64-byte naturally aligned cache blocks (Zic64b). No user-space source. */
        RISCV_ZIC64B,
        /** The minimal vector half-precision floating-point (Zvfhmin). Detected with riscv_hwprobe. */
        RISCV_ZVFHMIN,
        /** The vector data independent execution latency (Zvkt). Detected with riscv_hwprobe. */
        RISCV_ZVKT,
        /** The non-temporal locality hints (Zihintntl). Detected with riscv_hwprobe. */
        RISCV_ZIHINTNTL,
        /** The may-be-operations (Zimop). No user-space source: never detectable. */
        RISCV_ZIMOP,
        /** The compressed may-be-operations (Zcmop). No user-space source: never detectable. */
        RISCV_ZCMOP,
        /** The basic compressed instructions (Zcb). No user-space source: never detectable. */
        RISCV_ZCB,
        /** The supervisor-mode pointer masking (Supm). No user-space source: never detectable. */
        RISCV_SUPM,

        /** The CMOV conditional move instructions (CPUID.1:EDX bit 15). */
        X86_CMOV,
        /** The CMPXCHG8B instruction (CPUID.1:EDX bit 8). */
        X86_CX8,
        /** The x87 floating-point unit (CPUID.1:EDX bit 0). */
        X86_FPU,
        /** The FXSAVE and FXRSTOR instructions (CPUID.1:EDX bit 24). */
        X86_FXSR,
        /** The MMX instructions (CPUID.1:EDX bit 23). */
        X86_MMX,
        /** The SYSCALL and SYSRET instructions (CPUID.80000001h:EDX bit 11). */
        X86_SCE,
        /** The SSE instructions (CPUID.1:EDX bit 25). */
        X86_SSE,
        /** The LAHF and SAHF instructions in 64 bit mode (CPUID.80000001h:ECX bit 0). */
        X86_LAHF_SAHF,
        /** The OS saves the AVX state: OSXSAVE is set and XCR0 enables the SSE and AVX state. */
        X86_XSAVE_AVX,
        /** The OS saves the AVX-512 state: XCR0 enables the AVX state and the opmask and ZMM state. */
        X86_XSAVE_AVX512,

        /** The FP16 multiply with FMLAL and FMLSL instructions (FEAT_FHM). */
        ARM64_FHM
    };

    /**
     * @brief Report whether the host processor implements a feature.
     *
     * @param feature The feature to query. Values outside the enumeration are
     *    not supported.
     * @return true if the feature is implemented by the processor this process
     *    runs on, false otherwise (including an unknown value, or a feature of
     *    another architecture). A feature that isDetectable() reports as
     *    false also reports false. On x86, the AVX, AVX2, FMA3, F16C, AVX-VNNI,
     *    AVX10 and AVX-512 features also require that the operating system
     *    saves the state they use.
     */
    static bool isSupported(Feature feature);

    /**
     * @brief Report whether the host has a source for a feature.
     *
     * @details A feature with no source on any platform (for example
     *    RISCV_ZICNTR, which no user-space interface reports) is never
     *    detectable. A feature can also lack a source on one host: a RISC-V
     *    kernel without riscv_hwprobe leaves the hwprobe features undetectable,
     *    and a Linux kernel older than the one that defines a HWCAP bit leaves
     *    that bit undetectable.
     *    A feature that is not detectable reports false from isSupported(), but
     *    the answer false does not mean the feature is missing.
     *
     * @param feature The feature to query.
     * @return true if the host has a source for the feature, false otherwise
     *    (including an unknown value).
     */
    static bool isDetectable(Feature feature);

    /**
     * @brief The instruction set architecture this build runs on.
     *
     * @details The answer comes from the compiler predefined macros, so it is
     *    the architecture the code was compiled for, which is the host.
     *
     * @return The architecture, or ARCH_UNKNOWN if it is not one of the known.
     */
    static Architecture getArchitecture();

    /**
     * @brief The stable ASCII name of a feature, for diagnostics.
     *
     * @param feature The feature to name.
     * @return A name such as "x86.sse4.2", or NULL for an unknown value. The
     *    names are unique and do not change between releases.
     */
    static const char* getName(Feature feature);

    /**
     * @brief The architecture a feature belongs to.
     *
     * @details The x86 features report ARCH_X86, and they are also reported on
     *    ARCH_X86_64 hosts. The RISC-V features report ARCH_RISCV64, and they
     *    are also reported on ARCH_RISCV32 hosts.
     *
     * @param feature The feature to query.
     * @return The architecture of the feature, or ARCH_UNKNOWN for an unknown
     *    value.
     */
    static Architecture getFeatureArchitecture(Feature feature);

    /**
     * @brief The number of features in the enumeration.
     *
     * @return The features are the values from 0 to getFeatureCount() - 1.
     */
    static uint getFeatureCount();

    /**
     * @brief Get the feature of an index, for enumerating all the features.
     *
     * @param index The index, from 0 to getFeatureCount() - 1.
     * @param feature Receives the feature of the index.
     * @return true if @a index is valid, false otherwise (and @a feature is
     *    not written).
     */
    static bool getFeature(uint index, Feature& feature);

    /** The architecture profiles and levels that can be queried. */
    enum Profile {
        /** RISC-V RVA20U64, the 64 bit user mode profile of RISC-V Profiles 1.0. */
        RVA20U64,
        /** RISC-V RVA22U64, the 64 bit user mode profile of RISC-V Profiles 1.0. */
        RVA22U64,
        /** RISC-V RVA23U64, the 64 bit user mode profile of RISC-V Profiles 1.0. */
        RVA23U64,
        /** x86-64 microarchitecture level 1, the baseline of the x86-64 psABI. */
        X86_64_V1,
        /** x86-64 microarchitecture level 2 of the x86-64 psABI. */
        X86_64_V2,
        /** x86-64 microarchitecture level 3 of the x86-64 psABI. */
        X86_64_V3,
        /** x86-64 microarchitecture level 4 of the x86-64 psABI. */
        X86_64_V4,
        /** AArch64 ARMv8.0 (FP and Advanced SIMD). */
        ARMV8_0,
        /** AArch64 ARMv8.1, ARMv8.0 and LSE and RDM. */
        ARMV8_1,
        /** AArch64 ARMv8.2, ARMv8.1 and DCPoP. */
        ARMV8_2,
        /** AArch64 ARMv8.3, ARMv8.2 and JSCVT, FCMA and LRCPC. */
        ARMV8_3,
        /** AArch64 ARMv8.4, ARMv8.3 and DIT, FlagM, LRCPC2 and LSE2. */
        ARMV8_4,
        /** AArch64 ARMv8.5, ARMv8.4 and FRINTTS, FlagM2 and SB. */
        ARMV8_5,
        /** AArch64 ARMv9.0, ARMv8.5 and SVE2. */
        ARMV9_0
    };

    /** The answer of supports() for a profile. */
    enum ProfileSupport {
        /** The profile is of another architecture, or a requirement is known to be missing. */
        PROFILE_NO,
        /** Every detectable requirement is present, but a requirement cannot be detected on this host. */
        PROFILE_UNKNOWN,
        /** Every requirement is positively detected. */
        PROFILE_YES
    };

    /**
     * @brief The number of profiles, for enumerating them.
     *
     * @return The profiles are the values from 0 to getProfileCount() - 1, in
     *    the order of the enumeration: each level follows the level it includes.
     */
    static uint getProfileCount();

    /**
     * @brief Get the profile of an index, for enumerating all the profiles.
     *
     * @param index The index, from 0 to getProfileCount() - 1.
     * @param profile Receives the profile of the index.
     * @return true if @a index is valid, false otherwise (and @a profile is
     *    not written).
     */
    static bool getProfile(uint index, Profile& profile);

    /**
     * @brief The stable ASCII name of a profile, for diagnostics.
     *
     * @param profile The profile to name.
     * @return A name such as "RVA22U64" or "x86-64-v3", or NULL for an unknown
     *    value. The names are unique.
     */
    static const char* profileName(Profile profile);

    /**
     * @brief The architecture a profile belongs to.
     *
     * @param profile The profile to query.
     * @return The architecture of the profile, or ARCH_UNKNOWN for an unknown
     *    value.
     */
    static Architecture getProfileArchitecture(Profile profile);

    /**
     * @brief The number of requirements of a profile.
     *
     * @param profile The profile to query.
     * @return The number of features in the requirement table of the profile,
     *    or 0 for an unknown value.
     */
    static uint getProfileRequirementCount(Profile profile);

    /**
     * @brief Get one requirement of a profile.
     *
     * @param profile The profile to query.
     * @param index The index of the requirement, from 0 to
     *    getProfileRequirementCount(profile) - 1.
     * @param feature Receives the feature of the requirement.
     * @param detectable Receives false when the requirement has no user-space
     *    source on any platform. Such a requirement always makes the profile
     *    UNKNOWN (or NO, when another requirement is missing).
     * @return true if @a index is valid, false otherwise.
     */
    static bool getProfileRequirement(Profile profile, uint index, Feature& feature, bool& detectable);

    /**
     * @brief The condition of a profile requirement, if it has one.
     *
     * @details A conditional requirement applies only when its condition feature
     *    is supported. For example the FHM requirement of ARMv8.4 applies only
     *    to hosts that support FP16. If the condition is not detectable, the
     *    requirement is UNKNOWN.
     *
     * @param profile The profile to query.
     * @param index The index of the requirement.
     * @param condition Receives the condition feature, when the requirement has one.
     * @return true if the requirement is conditional, false otherwise (also for
     *    an invalid index).
     */
    static bool getProfileCondition(Profile profile, uint index, Feature& condition);

    /**
     * @brief Report whether the host implements a profile.
     *
     * @details The profile is NO if its architecture is not the host
     *    architecture, or if a requirement that isDetectable() reports is not
     *    supported. The profile is UNKNOWN if no requirement is missing but some
     *    requirement cannot be detected. Otherwise it is YES. The answer is
     *    never a guess.
     *
     * @param profile The profile to query.
     * @return The answer for the profile. An unknown value is NO.
     */
    static ProfileSupport supports(Profile profile);

    /**
     * @brief The highest RISC-V profile that the host supports.
     *
     * @param profile Receives the profile, when there is one.
     * @return true if a RISC-V profile is PROFILE_YES on this host, false
     *    otherwise.
     */
    static bool getBestRiscvProfile(Profile& profile);

    /**
     * @brief The highest x86-64 microarchitecture level that the host supports.
     *
     * @param profile Receives the level, when there is one.
     * @return true if an x86-64 level is PROFILE_YES on this host, false
     *    otherwise.
     */
    static bool getBestX86_64Profile(Profile& profile);

    /**
     * @brief The highest AArch64 architecture level that the host supports.
     *
     * @param profile Receives the level, when there is one.
     * @return true if an AArch64 level is PROFILE_YES on this host, false
     *    otherwise.
     */
    static bool getBestArm64Profile(Profile& profile);

    /**
     * @brief The vector length of the Scalable Vector Extension, in bytes.
     *
     * @details The value is read from the kernel with prctl(PR_SVE_GET_VL) on
     *    Linux arm64. The other platforms have no source for it.
     *
     * @return The SVE vector length in bytes (a multiple of 16), or 0 if the
     *    host has no SVE or the length is not known.
     */
    static uint getArm64SveVectorBytes();

    /**
     * @brief The vector register length of the RISC-V vector extension, in bytes.
     *
     * @details The value is VLEN / 8. It is read with the vsetvli instruction,
     *    which gives VLMAX for 8 bit elements and LMUL 1, so it does not need
     *    a privileged CSR. It is only read when the vector extension is
     *    reported. The other platforms have no RISC-V host.
     *
     * @return The vector register length in bytes, or 0 if the host has no
     *    vector extension.
     */
    static uint getRiscvVectorBytes();
};

/** @} */
#endif // __TBA_STL_OS_PROCESSORFEATURES_H
