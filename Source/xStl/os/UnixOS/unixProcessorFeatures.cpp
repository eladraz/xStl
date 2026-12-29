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
 * UNIX implementation of the platform part of cProcessorFeatures. Linux reads
 * the hardware capability bits from the auxiliary vector (AT_HWCAP and
 * AT_HWCAP2), the RISC-V extensions from riscv_hwprobe, and the SVE vector
 * length from prctl. Apple arm64 reads the hw.optional.arm sysctl keys. The
 * x86 features are detected by x86ProcessorFeatures.cpp.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#if defined(__linux__)
    #include <sys/auxv.h>
    #include <sys/syscall.h>
    #include <unistd.h>
#endif

#if defined(__linux__) && defined(__aarch64__)
    #include <sys/prctl.h>
#endif

#if defined(__APPLE__) && defined(__aarch64__)
    #include <sys/types.h>
    #include <sys/sysctl.h>
#endif

#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"
#include "../processorFeaturesDetail.h"

#if defined(__linux__) && defined(__aarch64__)
    // Bit numbers of AT_HWCAP and AT_HWCAP2, as in the Linux arm64 uapi header
    // asm/hwcap.h. They are defined here for C libraries whose headers do not
    // have them. HWCAP2 bits are only those listed by the kernel documentation.
    #ifndef AT_HWCAP2
        #define AT_HWCAP2 26
    #endif
    #ifndef HWCAP_FP
        #define HWCAP_FP (1UL << 0)
    #endif
    #ifndef HWCAP_ASIMD
        #define HWCAP_ASIMD (1UL << 1)
    #endif
    #ifndef HWCAP_AES
        #define HWCAP_AES (1UL << 3)
    #endif
    #ifndef HWCAP_PMULL
        #define HWCAP_PMULL (1UL << 4)
    #endif
    #ifndef HWCAP_SHA1
        #define HWCAP_SHA1 (1UL << 5)
    #endif
    #ifndef HWCAP_SHA2
        #define HWCAP_SHA2 (1UL << 6)
    #endif
    #ifndef HWCAP_CRC32
        #define HWCAP_CRC32 (1UL << 7)
    #endif
    #ifndef HWCAP_ATOMICS
        #define HWCAP_ATOMICS (1UL << 8)
    #endif
    #ifndef HWCAP_FPHP
        #define HWCAP_FPHP (1UL << 9)
    #endif
    #ifndef HWCAP_ASIMDDP
        #define HWCAP_ASIMDDP (1UL << 20)
    #endif
    #ifndef HWCAP_JSCVT
        #define HWCAP_JSCVT (1UL << 13)
    #endif
    #ifndef HWCAP_FCMA
        #define HWCAP_FCMA (1UL << 14)
    #endif
    #ifndef HWCAP_LRCPC
        #define HWCAP_LRCPC (1UL << 15)
    #endif
    #ifndef HWCAP_DCPOP
        #define HWCAP_DCPOP (1UL << 16)
    #endif
    #ifndef HWCAP_SHA3
        #define HWCAP_SHA3 (1UL << 17)
    #endif
    #ifndef HWCAP_SM3
        #define HWCAP_SM3 (1UL << 18)
    #endif
    #ifndef HWCAP_SM4
        #define HWCAP_SM4 (1UL << 19)
    #endif
    #ifndef HWCAP_SHA512
        #define HWCAP_SHA512 (1UL << 21)
    #endif
    #ifndef HWCAP_SVE
        #define HWCAP_SVE (1UL << 22)
    #endif
    #ifndef HWCAP_USCAT
        #define HWCAP_USCAT (1UL << 25)
    #endif
    #ifndef HWCAP_ILRCPC
        #define HWCAP_ILRCPC (1UL << 26)
    #endif
    #ifndef HWCAP_FLAGM
        #define HWCAP_FLAGM (1UL << 27)
    #endif
    #ifndef HWCAP_SSBS
        #define HWCAP_SSBS (1UL << 28)
    #endif
    #ifndef HWCAP_SB
        #define HWCAP_SB (1UL << 29)
    #endif
    #ifndef HWCAP_PACA
        #define HWCAP_PACA (1UL << 30)
    #endif
    #ifndef HWCAP2_DCPODP
        #define HWCAP2_DCPODP (1UL << 0)
    #endif
    #ifndef HWCAP2_SVE2
        #define HWCAP2_SVE2 (1UL << 1)
    #endif
    #ifndef HWCAP2_FLAGM2
        #define HWCAP2_FLAGM2 (1UL << 7)
    #endif
    #ifndef HWCAP2_FRINT
        #define HWCAP2_FRINT (1UL << 8)
    #endif
    #ifndef HWCAP2_I8MM
        #define HWCAP2_I8MM (1UL << 13)
    #endif
    #ifndef HWCAP2_BF16
        #define HWCAP2_BF16 (1UL << 14)
    #endif
    #ifndef HWCAP2_RNG
        #define HWCAP2_RNG (1UL << 16)
    #endif
    #ifndef HWCAP2_BTI
        #define HWCAP2_BTI (1UL << 17)
    #endif
    #ifndef HWCAP2_MTE
        #define HWCAP2_MTE (1UL << 18)
    #endif
    #ifndef HWCAP2_SME
        #define HWCAP2_SME (1UL << 23)
    #endif
    // prctl(PR_SVE_GET_VL) returns the vector length in the low 16 bits
    #ifndef PR_SVE_GET_VL
        #define PR_SVE_GET_VL 0x33
    #endif
    #ifndef PR_SVE_VL_LEN_MASK
        #define PR_SVE_VL_LEN_MASK 0xffff
    #endif
#endif

#if defined(__linux__) && defined(__arm__)
    // Bit numbers of AT_HWCAP and AT_HWCAP2 on 32 bit ARM (asm/hwcap.h)
    #ifndef AT_HWCAP2
        #define AT_HWCAP2 26
    #endif
    #ifndef HWCAP_NEON
        #define HWCAP_NEON (1UL << 12)
    #endif
    #ifndef HWCAP_VFPv3
        #define HWCAP_VFPv3 (1UL << 13)
    #endif
    #ifndef HWCAP_VFPv4
        #define HWCAP_VFPv4 (1UL << 16)
    #endif
    #ifndef HWCAP_IDIVA
        #define HWCAP_IDIVA (1UL << 17)
    #endif
    #ifndef HWCAP_IDIVT
        #define HWCAP_IDIVT (1UL << 18)
    #endif
    #ifndef HWCAP2_AES
        #define HWCAP2_AES (1UL << 0)
    #endif
    #ifndef HWCAP2_PMULL
        #define HWCAP2_PMULL (1UL << 1)
    #endif
    #ifndef HWCAP2_SHA1
        #define HWCAP2_SHA1 (1UL << 2)
    #endif
    #ifndef HWCAP2_SHA2
        #define HWCAP2_SHA2 (1UL << 3)
    #endif
    #ifndef HWCAP2_CRC32
        #define HWCAP2_CRC32 (1UL << 4)
    #endif
#endif

#if defined(__linux__) && defined(__riscv)
    // The riscv_hwprobe system call (number 258 on RISC-V Linux) and its
    // IMA_EXT_0 key. The bit numbers are those of asm/hwprobe.h. A bit that an
    // older kernel does not know is simply never set.
    #ifndef __NR_riscv_hwprobe
        #define __NR_riscv_hwprobe 258
    #endif
    #ifndef RISCV_HWPROBE_KEY_IMA_EXT_0
        #define RISCV_HWPROBE_KEY_IMA_EXT_0 4
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZBA
        #define RISCV_HWPROBE_EXT_ZBA (1ULL << 3)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZBB
        #define RISCV_HWPROBE_EXT_ZBB (1ULL << 4)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZBS
        #define RISCV_HWPROBE_EXT_ZBS (1ULL << 5)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZICBOZ
        #define RISCV_HWPROBE_EXT_ZICBOZ (1ULL << 6)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZBC
        #define RISCV_HWPROBE_EXT_ZBC (1ULL << 7)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVBB
        #define RISCV_HWPROBE_EXT_ZVBB (1ULL << 17)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVBC
        #define RISCV_HWPROBE_EXT_ZVBC (1ULL << 18)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVKNED
        #define RISCV_HWPROBE_EXT_ZVKNED (1ULL << 21)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVKNHA
        #define RISCV_HWPROBE_EXT_ZVKNHA (1ULL << 22)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVKNHB
        #define RISCV_HWPROBE_EXT_ZVKNHB (1ULL << 23)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZFH
        #define RISCV_HWPROBE_EXT_ZFH (1ULL << 27)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZFHMIN
        #define RISCV_HWPROBE_EXT_ZFHMIN (1ULL << 28)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVFH
        #define RISCV_HWPROBE_EXT_ZVFH (1ULL << 30)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZFA
        #define RISCV_HWPROBE_EXT_ZFA (1ULL << 32)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZACAS
        #define RISCV_HWPROBE_EXT_ZACAS (1ULL << 34)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZICOND
        #define RISCV_HWPROBE_EXT_ZICOND (1ULL << 35)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZIHINTPAUSE
        #define RISCV_HWPROBE_EXT_ZIHINTPAUSE (1ULL << 36)
    #endif
#endif

namespace {

#if defined(__linux__) && defined(__riscv)
// One key and value of riscv_hwprobe (struct riscv_hwprobe in the uapi header)
struct cRiscvHwprobePair
{
    long long m_key;
    unsigned long long m_value;
};
#endif

#if defined(__linux__) && (defined(__aarch64__) || defined(__arm__) || defined(__riscv))
// True if any bit of @a mask is set in an AT_HWCAP or AT_HWCAP2 word
bool hasHwcap(unsigned long word, unsigned long mask)
{
    return (word & mask) != 0;
}
#endif

#if defined(__APPLE__) && defined(__aarch64__)
// Reads an integer sysctl key. Returns false if the key does not exist, so
// an older macOS that lacks a newer key reports the feature as false.
bool readSysctlFlag(const char* name)
{
    int value = 0;
    size_t size = sizeof(value);
    if (sysctlbyname(name, &value, &size, NULL, 0) != 0)
        return false;
    return value != 0;
}
#endif

#if defined(__linux__) && defined(__aarch64__)
// Detects the AArch64 features from AT_HWCAP and AT_HWCAP2 (Linux kernel
// documentation, arm64/elf_hwcaps.rst). The HWCAP names follow the kernel.
void detectArm64Linux(cProcessorDetection& d)
{
    const unsigned long hwcap = getauxval(AT_HWCAP);
    const unsigned long hwcap2 = getauxval(AT_HWCAP2);

    d.setIf(cProcessorFeatures::ARM64_ATOMICS, hasHwcap(hwcap, HWCAP_ATOMICS));
    d.setIf(cProcessorFeatures::ARM64_RCPC, hasHwcap(hwcap, HWCAP_LRCPC));
    d.setIf(cProcessorFeatures::ARM64_FP16, hasHwcap(hwcap, HWCAP_FPHP));
    d.setIf(cProcessorFeatures::ARM64_FP, hasHwcap(hwcap, HWCAP_FP));
    d.setIf(cProcessorFeatures::ARM64_ASIMD, hasHwcap(hwcap, HWCAP_ASIMD));
    d.setIf(cProcessorFeatures::ARM64_DOTPROD, hasHwcap(hwcap, HWCAP_ASIMDDP));
    d.setIf(cProcessorFeatures::ARM64_JSCVT, hasHwcap(hwcap, HWCAP_JSCVT));
    d.setIf(cProcessorFeatures::ARM64_FCMA, hasHwcap(hwcap, HWCAP_FCMA));
    d.setIf(cProcessorFeatures::ARM64_FLAGM, hasHwcap(hwcap, HWCAP_FLAGM));
    d.setIf(cProcessorFeatures::ARM64_AES, hasHwcap(hwcap, HWCAP_AES));
    d.setIf(cProcessorFeatures::ARM64_PMULL, hasHwcap(hwcap, HWCAP_PMULL));
    d.setIf(cProcessorFeatures::ARM64_SHA1, hasHwcap(hwcap, HWCAP_SHA1));
    d.setIf(cProcessorFeatures::ARM64_SHA2, hasHwcap(hwcap, HWCAP_SHA2));
    d.setIf(cProcessorFeatures::ARM64_SHA3, hasHwcap(hwcap, HWCAP_SHA3));
    d.setIf(cProcessorFeatures::ARM64_SHA512, hasHwcap(hwcap, HWCAP_SHA512));
    d.setIf(cProcessorFeatures::ARM64_SM3, hasHwcap(hwcap, HWCAP_SM3));
    d.setIf(cProcessorFeatures::ARM64_SM4, hasHwcap(hwcap, HWCAP_SM4));
    d.setIf(cProcessorFeatures::ARM64_CRC32, hasHwcap(hwcap, HWCAP_CRC32));
    d.setIf(cProcessorFeatures::ARM64_SVE, hasHwcap(hwcap, HWCAP_SVE));
    d.setIf(cProcessorFeatures::ARM64_DCPOP, hasHwcap(hwcap, HWCAP_DCPOP));
    d.setIf(cProcessorFeatures::ARM64_LSE2, hasHwcap(hwcap, HWCAP_USCAT));
    d.setIf(cProcessorFeatures::ARM64_RCPC2, hasHwcap(hwcap, HWCAP_ILRCPC));
    d.setIf(cProcessorFeatures::ARM64_SSBS, hasHwcap(hwcap, HWCAP_SSBS));
    d.setIf(cProcessorFeatures::ARM64_SB, hasHwcap(hwcap, HWCAP_SB));
    // PACA is the architected address authentication (FEAT_PAuth)
    d.setIf(cProcessorFeatures::ARM64_PAUTH, hasHwcap(hwcap, HWCAP_PACA));

    d.setIf(cProcessorFeatures::ARM64_DPB2, hasHwcap(hwcap2, HWCAP2_DCPODP));
    d.setIf(cProcessorFeatures::ARM64_SVE2, hasHwcap(hwcap2, HWCAP2_SVE2));
    d.setIf(cProcessorFeatures::ARM64_FLAGM2, hasHwcap(hwcap2, HWCAP2_FLAGM2));
    d.setIf(cProcessorFeatures::ARM64_FRINTTS, hasHwcap(hwcap2, HWCAP2_FRINT));
    d.setIf(cProcessorFeatures::ARM64_I8MM, hasHwcap(hwcap2, HWCAP2_I8MM));
    d.setIf(cProcessorFeatures::ARM64_BF16, hasHwcap(hwcap2, HWCAP2_BF16));
    d.setIf(cProcessorFeatures::ARM64_RNG, hasHwcap(hwcap2, HWCAP2_RNG));
    d.setIf(cProcessorFeatures::ARM64_BTI, hasHwcap(hwcap2, HWCAP2_BTI));
    d.setIf(cProcessorFeatures::ARM64_MTE, hasHwcap(hwcap2, HWCAP2_MTE));
    d.setIf(cProcessorFeatures::ARM64_SME, hasHwcap(hwcap2, HWCAP2_SME));

    // The SVE vector length is per thread; this is the length of the calling
    // thread, which is what the kernel reports for the vector registers.
    if (d.test(cProcessorFeatures::ARM64_SVE))
    {
        long length = prctl(PR_SVE_GET_VL);
        if (length >= 0)
            d.m_sveBytes = (uint)((unsigned long)length & PR_SVE_VL_LEN_MASK);
    }
}
#endif

#if defined(__APPLE__) && defined(__aarch64__)
// Detects the AArch64 features of Apple silicon with the hw.optional.arm
// sysctl keys. Features without a key (SVE, SVE2, SM3, SM4, MTE) report false.
void detectArm64Apple(cProcessorDetection& d)
{
    d.setIf(cProcessorFeatures::ARM64_ATOMICS, readSysctlFlag("hw.optional.arm.FEAT_LSE"));
    d.setIf(cProcessorFeatures::ARM64_RCPC, readSysctlFlag("hw.optional.arm.FEAT_LRCPC"));
    d.setIf(cProcessorFeatures::ARM64_FP16, readSysctlFlag("hw.optional.arm.FEAT_FP16"));
    d.setIf(cProcessorFeatures::ARM64_FP, readSysctlFlag("hw.optional.floatingpoint"));
    d.setIf(cProcessorFeatures::ARM64_ASIMD, readSysctlFlag("hw.optional.AdvSIMD"));
    d.setIf(cProcessorFeatures::ARM64_DOTPROD, readSysctlFlag("hw.optional.arm.FEAT_DotProd"));
    d.setIf(cProcessorFeatures::ARM64_I8MM, readSysctlFlag("hw.optional.arm.FEAT_I8MM"));
    d.setIf(cProcessorFeatures::ARM64_BF16, readSysctlFlag("hw.optional.arm.FEAT_BF16"));
    d.setIf(cProcessorFeatures::ARM64_LSE2, readSysctlFlag("hw.optional.arm.FEAT_LSE2"));
    d.setIf(cProcessorFeatures::ARM64_RCPC2, readSysctlFlag("hw.optional.arm.FEAT_LRCPC2"));
    d.setIf(cProcessorFeatures::ARM64_JSCVT, readSysctlFlag("hw.optional.arm.FEAT_JSCVT"));
    d.setIf(cProcessorFeatures::ARM64_FCMA, readSysctlFlag("hw.optional.arm.FEAT_FCMA"));
    d.setIf(cProcessorFeatures::ARM64_FRINTTS, readSysctlFlag("hw.optional.arm.FEAT_FRINTTS"));
    d.setIf(cProcessorFeatures::ARM64_FLAGM, readSysctlFlag("hw.optional.arm.FEAT_FlagM"));
    d.setIf(cProcessorFeatures::ARM64_FLAGM2, readSysctlFlag("hw.optional.arm.FEAT_FlagM2"));
    d.setIf(cProcessorFeatures::ARM64_AES, readSysctlFlag("hw.optional.arm.FEAT_AES"));
    d.setIf(cProcessorFeatures::ARM64_PMULL, readSysctlFlag("hw.optional.arm.FEAT_PMULL"));
    d.setIf(cProcessorFeatures::ARM64_SHA1, readSysctlFlag("hw.optional.arm.FEAT_SHA1"));
    d.setIf(cProcessorFeatures::ARM64_SHA2, readSysctlFlag("hw.optional.arm.FEAT_SHA256"));
    d.setIf(cProcessorFeatures::ARM64_SHA3, readSysctlFlag("hw.optional.arm.FEAT_SHA3"));
    d.setIf(cProcessorFeatures::ARM64_SHA512, readSysctlFlag("hw.optional.arm.FEAT_SHA512"));
    // CRC32 also has the legacy key of older macOS releases
    d.setIf(cProcessorFeatures::ARM64_CRC32, readSysctlFlag("hw.optional.arm.FEAT_CRC32") ||
        readSysctlFlag("hw.optional.armv8_crc32"));
    d.setIf(cProcessorFeatures::ARM64_SB, readSysctlFlag("hw.optional.arm.FEAT_SB"));
    d.setIf(cProcessorFeatures::ARM64_SSBS, readSysctlFlag("hw.optional.arm.FEAT_SSBS"));
    d.setIf(cProcessorFeatures::ARM64_BTI, readSysctlFlag("hw.optional.arm.FEAT_BTI"));
    d.setIf(cProcessorFeatures::ARM64_PAUTH, readSysctlFlag("hw.optional.arm.FEAT_PAuth"));
    d.setIf(cProcessorFeatures::ARM64_DCPOP, readSysctlFlag("hw.optional.arm.FEAT_DPB"));
    d.setIf(cProcessorFeatures::ARM64_DPB2, readSysctlFlag("hw.optional.arm.FEAT_DPB2"));
    d.setIf(cProcessorFeatures::ARM64_RNG, readSysctlFlag("hw.optional.arm.FEAT_RNG"));
    d.setIf(cProcessorFeatures::ARM64_SME, readSysctlFlag("hw.optional.arm.FEAT_SME"));

    // Always false: this build reads no sysctl key for ARM64_SVE, ARM64_SVE2,
    // ARM64_MTE, ARM64_SM3 and ARM64_SM4, so they are not reported.
}
#endif

#if defined(__linux__) && defined(__arm__)
// Detects the AArch32 features from AT_HWCAP and AT_HWCAP2
void detectArm32Linux(cProcessorDetection& d)
{
    const unsigned long hwcap = getauxval(AT_HWCAP);
    const unsigned long hwcap2 = getauxval(AT_HWCAP2);

    d.setIf(cProcessorFeatures::ARM32_NEON, hasHwcap(hwcap, HWCAP_NEON));
    d.setIf(cProcessorFeatures::ARM32_VFPV3, hasHwcap(hwcap, HWCAP_VFPv3));
    d.setIf(cProcessorFeatures::ARM32_VFPV4, hasHwcap(hwcap, HWCAP_VFPv4));
    d.setIf(cProcessorFeatures::ARM32_IDIV_ARM, hasHwcap(hwcap, HWCAP_IDIVA));
    d.setIf(cProcessorFeatures::ARM32_IDIV_THUMB, hasHwcap(hwcap, HWCAP_IDIVT));

    d.setIf(cProcessorFeatures::ARM32_AES, hasHwcap(hwcap2, HWCAP2_AES));
    d.setIf(cProcessorFeatures::ARM32_PMULL, hasHwcap(hwcap2, HWCAP2_PMULL));
    d.setIf(cProcessorFeatures::ARM32_SHA1, hasHwcap(hwcap2, HWCAP2_SHA1));
    d.setIf(cProcessorFeatures::ARM32_SHA2, hasHwcap(hwcap2, HWCAP2_SHA2));
    d.setIf(cProcessorFeatures::ARM32_CRC32, hasHwcap(hwcap2, HWCAP2_CRC32));
}
#endif

#if defined(__linux__) && defined(__riscv)
// Detects the RISC-V base letters from AT_HWCAP. Bit n of the word is the
// letter 'a' + n, so bit 'i' - 'a' is the I extension.
void detectRiscvLetters(cProcessorDetection& d)
{
    const unsigned long hwcap = getauxval(AT_HWCAP);
    d.setIf(cProcessorFeatures::RISCV_I, hasHwcap(hwcap, 1UL << ('i' - 'a')));
    d.setIf(cProcessorFeatures::RISCV_M, hasHwcap(hwcap, 1UL << ('m' - 'a')));
    d.setIf(cProcessorFeatures::RISCV_A, hasHwcap(hwcap, 1UL << ('a' - 'a')));
    d.setIf(cProcessorFeatures::RISCV_F, hasHwcap(hwcap, 1UL << ('f' - 'a')));
    d.setIf(cProcessorFeatures::RISCV_D, hasHwcap(hwcap, 1UL << ('d' - 'a')));
    d.setIf(cProcessorFeatures::RISCV_Q, hasHwcap(hwcap, 1UL << ('q' - 'a')));
    d.setIf(cProcessorFeatures::RISCV_C, hasHwcap(hwcap, 1UL << ('c' - 'a')));
    d.setIf(cProcessorFeatures::RISCV_V, hasHwcap(hwcap, 1UL << ('v' - 'a')));
}

// Reads VLMAX for 8 bit elements and LMUL 1, which is VLEN / 8 bytes. The
// instruction is only executed when the vector extension is reported. The
// vsetvli form does not read the vlenb CSR, which some kernels do not allow
// in user mode.
unsigned int readRiscvVectorBytes()
{
    unsigned long vlmax = 0;
    __asm__ volatile(
        ".option push\n\t"
        ".option arch, +v\n\t"
        "vsetvli %0, zero, e8, m1, ta, ma\n\t"
        ".option pop"
        : "=r"(vlmax));
    return (unsigned int)vlmax;
}

// Detects the RISC-V extensions with riscv_hwprobe. A kernel without the call
// (ENOSYS) leaves every extension beyond the letters false. A bit the kernel
// does not know is false too. The features with no bit in the uapi header
// used here (Zicbom, Zicntr, Zihpm, Zawrs) are false.
void detectRiscvHwprobe(cProcessorDetection& d)
{
    cRiscvHwprobePair pair;
    pair.m_key = RISCV_HWPROBE_KEY_IMA_EXT_0;
    pair.m_value = 0;

    // cpusetsize 0 and cpus NULL with flags 0: the query covers all online CPUs
    long result = syscall(__NR_riscv_hwprobe, &pair, 1UL, 0UL, (void*)NULL, 0UL);
    if (result != 0 || pair.m_key != RISCV_HWPROBE_KEY_IMA_EXT_0)
        return;

    const unsigned long long value = pair.m_value;
    d.setIf(cProcessorFeatures::RISCV_ZBA, (value & RISCV_HWPROBE_EXT_ZBA) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZBB, (value & RISCV_HWPROBE_EXT_ZBB) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZBS, (value & RISCV_HWPROBE_EXT_ZBS) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZBC, (value & RISCV_HWPROBE_EXT_ZBC) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZICOND, (value & RISCV_HWPROBE_EXT_ZICOND) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZFH, (value & RISCV_HWPROBE_EXT_ZFH) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZFHMIN, (value & RISCV_HWPROBE_EXT_ZFHMIN) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZFA, (value & RISCV_HWPROBE_EXT_ZFA) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZICBOZ, (value & RISCV_HWPROBE_EXT_ZICBOZ) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZIHINTPAUSE, (value & RISCV_HWPROBE_EXT_ZIHINTPAUSE) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZACAS, (value & RISCV_HWPROBE_EXT_ZACAS) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZVBB, (value & RISCV_HWPROBE_EXT_ZVBB) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZVBC, (value & RISCV_HWPROBE_EXT_ZVBC) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZVKNED, (value & RISCV_HWPROBE_EXT_ZVKNED) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZVKNHA, (value & RISCV_HWPROBE_EXT_ZVKNHA) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZVKNHB, (value & RISCV_HWPROBE_EXT_ZVKNHB) != 0);
    d.setIf(cProcessorFeatures::RISCV_ZVFH, (value & RISCV_HWPROBE_EXT_ZVFH) != 0);

    // Always false: no bit of this key is used for Zicbom, Zicntr, Zihpm and
    // Zawrs, so they are not reported.
}
#endif

} // anonymous namespace

void detectHostProcessorFeatures(cProcessorDetection& detection)
{
#if defined(XSTL_PF_X86_HOST)
    detectX86ProcessorFeatures(detection);
#endif

#if defined(__linux__) && defined(__aarch64__)
    detectArm64Linux(detection);
#elif defined(__APPLE__) && defined(__aarch64__)
    detectArm64Apple(detection);
#endif

#if defined(__linux__) && defined(__arm__)
    detectArm32Linux(detection);
#endif

#if defined(__linux__) && defined(__riscv)
    detectRiscvLetters(detection);
    detectRiscvHwprobe(detection);
    if (detection.test(cProcessorFeatures::RISCV_V))
        detection.m_riscvVectorBytes = readRiscvVectorBytes();
#endif

    // Windows ARM32, macOS and the RISC-V platforms beyond Linux have no
    // source for the features above: they are left false.
}
