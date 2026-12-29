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
    #include <stdio.h>
    #include <sys/auxv.h>
    #include <sys/syscall.h>
    #include <sys/utsname.h>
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
    #ifndef HWCAP_ASIMDRDM
        #define HWCAP_ASIMDRDM (1UL << 12)
    #endif
    #ifndef HWCAP_ASIMDDP
        #define HWCAP_ASIMDDP (1UL << 20)
    #endif
    #ifndef HWCAP_DIT
        #define HWCAP_DIT (1UL << 24)
    #endif
    #ifndef HWCAP_ASIMDFHM
        #define HWCAP_ASIMDFHM (1UL << 14)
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
    #ifndef HWCAP2_AFP
        #define HWCAP2_AFP (1UL << 20)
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
    #ifndef RISCV_HWPROBE_KEY_BASE_BEHAVIOR
        #define RISCV_HWPROBE_KEY_BASE_BEHAVIOR 3
    #endif
    #ifndef RISCV_HWPROBE_BASE_BEHAVIOR_IMA
        #define RISCV_HWPROBE_BASE_BEHAVIOR_IMA (1ULL << 0)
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
    #ifndef RISCV_HWPROBE_EXT_ZKT
        #define RISCV_HWPROBE_EXT_ZKT (1ULL << 16)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVKT
        #define RISCV_HWPROBE_EXT_ZVKT (1ULL << 26)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZFH
        #define RISCV_HWPROBE_EXT_ZFH (1ULL << 27)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZFHMIN
        #define RISCV_HWPROBE_EXT_ZFHMIN (1ULL << 28)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZIHINTNTL
        #define RISCV_HWPROBE_EXT_ZIHINTNTL (1ULL << 29)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVFH
        #define RISCV_HWPROBE_EXT_ZVFH (1ULL << 30)
    #endif
    #ifndef RISCV_HWPROBE_EXT_ZVFHMIN
        #define RISCV_HWPROBE_EXT_ZVFHMIN (1ULL << 31)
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

#if defined(__linux__)
// The kernel versions below are major * 100 + minor. The oldest kernel that
// the detection is written for is 5.10; a kernel older than the version that
// defines a bit leaves the bit unknown, so an old kernel cannot report a
// missing feature by mistake.
const int KERNEL_BASELINE = 510;
// A bit that is defined by the kernel of this version: riscv_hwprobe IMA_EXT_0
// (its bits up to ZICOND were checked against the 6.6 uapi header)
const int KERNEL_HWPROBE_EXT = 606;
// A bit only known when the kernel sets it: the kernel that defines it is not
// verified here, so a clear bit means "unknown", not "missing"
const int KNOWN_IF_SET = -1;

// The running kernel as major * 100 + minor, or 0 when uname does not say
int readKernelVersion()
{
    struct utsname name;
    int major = 0;
    int minor = 0;
    if (uname(&name) != 0 || sscanf(name.release, "%d.%d", &major, &minor) != 2)
        return 0;
    return major * 100 + minor;
}

int kernelVersion()
{
    static const int version = readKernelVersion();
    return version;
}

// Sets @a feature from one bit of a word. A set bit is always known, since the
// kernel defines it. A clear bit is known (and reports the feature missing)
// only when the running kernel is at least @a minKernel.
void setBitIf(cProcessorDetection& d, cProcessorFeatures::Feature feature,
    unsigned long long word, unsigned long long mask, int minKernel = KERNEL_BASELINE)
{
    const bool set = (word & mask) != 0;
    if (set || (minKernel != KNOWN_IF_SET && kernelVersion() >= minKernel))
        d.setIf(feature, set);
}
#endif

#if defined(__linux__) && defined(__aarch64__)
// Detects the AArch64 features from AT_HWCAP and AT_HWCAP2 (Linux kernel
// documentation, arm64/elf_hwcaps.rst). The HWCAP names follow the kernel.
void detectArm64Linux(cProcessorDetection& d)
{
    const unsigned long hwcap = getauxval(AT_HWCAP);
    const unsigned long hwcap2 = getauxval(AT_HWCAP2);

    setBitIf(d, cProcessorFeatures::ARM64_ATOMICS, hwcap, HWCAP_ATOMICS);
    setBitIf(d, cProcessorFeatures::ARM64_RCPC, hwcap, HWCAP_LRCPC);
    setBitIf(d, cProcessorFeatures::ARM64_FP16, hwcap, HWCAP_FPHP);
    setBitIf(d, cProcessorFeatures::ARM64_FP, hwcap, HWCAP_FP);
    setBitIf(d, cProcessorFeatures::ARM64_ASIMD, hwcap, HWCAP_ASIMD);
    setBitIf(d, cProcessorFeatures::ARM64_RDM, hwcap, HWCAP_ASIMDRDM);
    setBitIf(d, cProcessorFeatures::ARM64_DOTPROD, hwcap, HWCAP_ASIMDDP);
    setBitIf(d, cProcessorFeatures::ARM64_JSCVT, hwcap, HWCAP_JSCVT);
    setBitIf(d, cProcessorFeatures::ARM64_FCMA, hwcap, HWCAP_FCMA);
    setBitIf(d, cProcessorFeatures::ARM64_FLAGM, hwcap, HWCAP_FLAGM);
    setBitIf(d, cProcessorFeatures::ARM64_AES, hwcap, HWCAP_AES);
    setBitIf(d, cProcessorFeatures::ARM64_PMULL, hwcap, HWCAP_PMULL);
    setBitIf(d, cProcessorFeatures::ARM64_SHA1, hwcap, HWCAP_SHA1);
    setBitIf(d, cProcessorFeatures::ARM64_SHA2, hwcap, HWCAP_SHA2);
    setBitIf(d, cProcessorFeatures::ARM64_SHA3, hwcap, HWCAP_SHA3);
    setBitIf(d, cProcessorFeatures::ARM64_SHA512, hwcap, HWCAP_SHA512);
    setBitIf(d, cProcessorFeatures::ARM64_SM3, hwcap, HWCAP_SM3);
    setBitIf(d, cProcessorFeatures::ARM64_SM4, hwcap, HWCAP_SM4);
    setBitIf(d, cProcessorFeatures::ARM64_CRC32, hwcap, HWCAP_CRC32);
    setBitIf(d, cProcessorFeatures::ARM64_SVE, hwcap, HWCAP_SVE);
    setBitIf(d, cProcessorFeatures::ARM64_DCPOP, hwcap, HWCAP_DCPOP);
    setBitIf(d, cProcessorFeatures::ARM64_LSE2, hwcap, HWCAP_USCAT);
    setBitIf(d, cProcessorFeatures::ARM64_RCPC2, hwcap, HWCAP_ILRCPC);
    setBitIf(d, cProcessorFeatures::ARM64_SSBS, hwcap, HWCAP_SSBS);
    setBitIf(d, cProcessorFeatures::ARM64_SB, hwcap, HWCAP_SB);
    // PACA is the architected address authentication (FEAT_PAuth)
    setBitIf(d, cProcessorFeatures::ARM64_PAUTH, hwcap, HWCAP_PACA);

    setBitIf(d, cProcessorFeatures::ARM64_DPB2, hwcap2, HWCAP2_DCPODP);
    // SVE2 and SME were defined by kernels after the baseline (believed 5.14 and 5.19)
    setBitIf(d, cProcessorFeatures::ARM64_SVE2, hwcap2, HWCAP2_SVE2, 514);
    setBitIf(d, cProcessorFeatures::ARM64_FLAGM2, hwcap2, HWCAP2_FLAGM2);
    setBitIf(d, cProcessorFeatures::ARM64_FRINTTS, hwcap2, HWCAP2_FRINT);
    setBitIf(d, cProcessorFeatures::ARM64_I8MM, hwcap2, HWCAP2_I8MM);
    setBitIf(d, cProcessorFeatures::ARM64_BF16, hwcap2, HWCAP2_BF16);
    setBitIf(d, cProcessorFeatures::ARM64_RNG, hwcap2, HWCAP2_RNG);
    setBitIf(d, cProcessorFeatures::ARM64_AFP, hwcap2, HWCAP2_AFP);
    setBitIf(d, cProcessorFeatures::ARM64_BTI, hwcap2, HWCAP2_BTI);
    setBitIf(d, cProcessorFeatures::ARM64_MTE, hwcap2, HWCAP2_MTE);
    setBitIf(d, cProcessorFeatures::ARM64_SME, hwcap2, HWCAP2_SME, 519);
    // The HWCAP_DIT bit: its kernel version is not verified, so a clear bit is unknown
    setBitIf(d, cProcessorFeatures::ARM64_DIT, hwcap, HWCAP_DIT, KNOWN_IF_SET);
    setBitIf(d, cProcessorFeatures::ARM64_FHM, hwcap, HWCAP_ASIMDFHM);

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
// Sets @a feature from a sysctl key. A missing key leaves the feature unknown.
void setSysctlIf(cProcessorDetection& d, cProcessorFeatures::Feature feature, const char* name)
{
    int value = 0;
    size_t size = sizeof(value);
    if (sysctlbyname(name, &value, &size, NULL, 0) == 0)
        d.setIf(feature, value != 0);
}

// Detects the AArch64 features of Apple silicon with the hw.optional.arm
// sysctl keys. Features without a key (SVE, SVE2, SM3, SM4, MTE) report false.
void detectArm64Apple(cProcessorDetection& d)
{
    setSysctlIf(d, cProcessorFeatures::ARM64_ATOMICS, "hw.optional.arm.FEAT_LSE");
    setSysctlIf(d, cProcessorFeatures::ARM64_RCPC, "hw.optional.arm.FEAT_LRCPC");
    setSysctlIf(d, cProcessorFeatures::ARM64_FP16, "hw.optional.arm.FEAT_FP16");
    setSysctlIf(d, cProcessorFeatures::ARM64_FP, "hw.optional.floatingpoint");
    // The key of Advanced SIMD is hw.optional.arm.AdvSIMD; hw.optional.neon is the older name
    setSysctlIf(d, cProcessorFeatures::ARM64_ASIMD, "hw.optional.arm.AdvSIMD");
    if (!d.isKnown(cProcessorFeatures::ARM64_ASIMD))
        setSysctlIf(d, cProcessorFeatures::ARM64_ASIMD, "hw.optional.neon");
    setSysctlIf(d, cProcessorFeatures::ARM64_RDM, "hw.optional.arm.FEAT_RDM");
    setSysctlIf(d, cProcessorFeatures::ARM64_FHM, "hw.optional.arm.FEAT_FHM");
    setSysctlIf(d, cProcessorFeatures::ARM64_DOTPROD, "hw.optional.arm.FEAT_DotProd");
    setSysctlIf(d, cProcessorFeatures::ARM64_I8MM, "hw.optional.arm.FEAT_I8MM");
    setSysctlIf(d, cProcessorFeatures::ARM64_BF16, "hw.optional.arm.FEAT_BF16");
    setSysctlIf(d, cProcessorFeatures::ARM64_LSE2, "hw.optional.arm.FEAT_LSE2");
    setSysctlIf(d, cProcessorFeatures::ARM64_RCPC2, "hw.optional.arm.FEAT_LRCPC2");
    setSysctlIf(d, cProcessorFeatures::ARM64_JSCVT, "hw.optional.arm.FEAT_JSCVT");
    setSysctlIf(d, cProcessorFeatures::ARM64_FCMA, "hw.optional.arm.FEAT_FCMA");
    setSysctlIf(d, cProcessorFeatures::ARM64_FRINTTS, "hw.optional.arm.FEAT_FRINTTS");
    setSysctlIf(d, cProcessorFeatures::ARM64_FLAGM, "hw.optional.arm.FEAT_FlagM");
    setSysctlIf(d, cProcessorFeatures::ARM64_FLAGM2, "hw.optional.arm.FEAT_FlagM2");
    setSysctlIf(d, cProcessorFeatures::ARM64_AES, "hw.optional.arm.FEAT_AES");
    setSysctlIf(d, cProcessorFeatures::ARM64_PMULL, "hw.optional.arm.FEAT_PMULL");
    setSysctlIf(d, cProcessorFeatures::ARM64_SHA1, "hw.optional.arm.FEAT_SHA1");
    setSysctlIf(d, cProcessorFeatures::ARM64_SHA2, "hw.optional.arm.FEAT_SHA256");
    setSysctlIf(d, cProcessorFeatures::ARM64_SHA3, "hw.optional.arm.FEAT_SHA3");
    setSysctlIf(d, cProcessorFeatures::ARM64_SHA512, "hw.optional.arm.FEAT_SHA512");
    // CRC32 also has the legacy key of older macOS releases
    setSysctlIf(d, cProcessorFeatures::ARM64_CRC32, "hw.optional.arm.FEAT_CRC32");
    if (!d.isKnown(cProcessorFeatures::ARM64_CRC32))
        setSysctlIf(d, cProcessorFeatures::ARM64_CRC32, "hw.optional.armv8_crc32");
    setSysctlIf(d, cProcessorFeatures::ARM64_DIT, "hw.optional.arm.FEAT_DIT");
    setSysctlIf(d, cProcessorFeatures::ARM64_SB, "hw.optional.arm.FEAT_SB");
    setSysctlIf(d, cProcessorFeatures::ARM64_SSBS, "hw.optional.arm.FEAT_SSBS");
    setSysctlIf(d, cProcessorFeatures::ARM64_AFP, "hw.optional.arm.FEAT_AFP");
    setSysctlIf(d, cProcessorFeatures::ARM64_BTI, "hw.optional.arm.FEAT_BTI");
    setSysctlIf(d, cProcessorFeatures::ARM64_PAUTH, "hw.optional.arm.FEAT_PAuth");
    setSysctlIf(d, cProcessorFeatures::ARM64_DCPOP, "hw.optional.arm.FEAT_DPB");
    setSysctlIf(d, cProcessorFeatures::ARM64_DPB2, "hw.optional.arm.FEAT_DPB2");
    setSysctlIf(d, cProcessorFeatures::ARM64_RNG, "hw.optional.arm.FEAT_RNG");
    setSysctlIf(d, cProcessorFeatures::ARM64_SME, "hw.optional.arm.FEAT_SME");

    // This build reads no sysctl key for ARM64_SVE, ARM64_SVE2, ARM64_MTE,
    // ARM64_SM3 and ARM64_SM4, so they have no source here (not detectable).
}
#endif

#if defined(__linux__) && defined(__arm__)
// Detects the AArch32 features from AT_HWCAP and AT_HWCAP2
void detectArm32Linux(cProcessorDetection& d)
{
    const unsigned long hwcap = getauxval(AT_HWCAP);
    const unsigned long hwcap2 = getauxval(AT_HWCAP2);

    setBitIf(d, cProcessorFeatures::ARM32_NEON, hwcap, HWCAP_NEON);
    setBitIf(d, cProcessorFeatures::ARM32_VFPV3, hwcap, HWCAP_VFPv3);
    setBitIf(d, cProcessorFeatures::ARM32_VFPV4, hwcap, HWCAP_VFPv4);
    setBitIf(d, cProcessorFeatures::ARM32_IDIV_ARM, hwcap, HWCAP_IDIVA);
    setBitIf(d, cProcessorFeatures::ARM32_IDIV_THUMB, hwcap, HWCAP_IDIVT);

    setBitIf(d, cProcessorFeatures::ARM32_AES, hwcap2, HWCAP2_AES);
    setBitIf(d, cProcessorFeatures::ARM32_PMULL, hwcap2, HWCAP2_PMULL);
    setBitIf(d, cProcessorFeatures::ARM32_SHA1, hwcap2, HWCAP2_SHA1);
    setBitIf(d, cProcessorFeatures::ARM32_SHA2, hwcap2, HWCAP2_SHA2);
    setBitIf(d, cProcessorFeatures::ARM32_CRC32, hwcap2, HWCAP2_CRC32);
}
#endif

#if defined(__linux__) && defined(__riscv)
// Detects the RISC-V base letters from AT_HWCAP. Bit n of the word is the
// letter 'a' + n, so bit 'i' - 'a' is the I extension.
void detectRiscvLetters(cProcessorDetection& d)
{
    const unsigned long hwcap = getauxval(AT_HWCAP);
    setBitIf(d, cProcessorFeatures::RISCV_I, hwcap, 1UL << ('i' - 'a'));
    setBitIf(d, cProcessorFeatures::RISCV_M, hwcap, 1UL << ('m' - 'a'));
    setBitIf(d, cProcessorFeatures::RISCV_A, hwcap, 1UL << ('a' - 'a'));
    setBitIf(d, cProcessorFeatures::RISCV_F, hwcap, 1UL << ('f' - 'a'));
    setBitIf(d, cProcessorFeatures::RISCV_D, hwcap, 1UL << ('d' - 'a'));
    setBitIf(d, cProcessorFeatures::RISCV_Q, hwcap, 1UL << ('q' - 'a'));
    setBitIf(d, cProcessorFeatures::RISCV_C, hwcap, 1UL << ('c' - 'a'));
    // The V letter bit: the kernel version that defines it is not verified here
    setBitIf(d, cProcessorFeatures::RISCV_V, hwcap, 1UL << ('v' - 'a'), KNOWN_IF_SET);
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

// Detects the base instruction set from riscv_hwprobe BASE_BEHAVIOR. When the
// kernel reports the IMA base, the Zicsr and Zifencei instructions are part of
// it, so both are present. Without the IMA bit nothing is set, so they stay
// unknown.
void detectRiscvBaseBehavior(cProcessorDetection& d)
{
    cRiscvHwprobePair pair;
    pair.m_key = RISCV_HWPROBE_KEY_BASE_BEHAVIOR;
    pair.m_value = 0;
    long result = syscall(__NR_riscv_hwprobe, &pair, 1UL, 0UL, (void*)NULL, 0UL);
    if (result != 0 || pair.m_key != RISCV_HWPROBE_KEY_BASE_BEHAVIOR)
        return;
    if ((pair.m_value & RISCV_HWPROBE_BASE_BEHAVIOR_IMA) != 0)
    {
        d.setIf(cProcessorFeatures::RISCV_ZICSR, true);
        d.setIf(cProcessorFeatures::RISCV_ZIFENCEI, true);
    }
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
    setBitIf(d, cProcessorFeatures::RISCV_ZBA, value, RISCV_HWPROBE_EXT_ZBA, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZBB, value, RISCV_HWPROBE_EXT_ZBB, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZBS, value, RISCV_HWPROBE_EXT_ZBS, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZBC, value, RISCV_HWPROBE_EXT_ZBC, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZICOND, value, RISCV_HWPROBE_EXT_ZICOND, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZFH, value, RISCV_HWPROBE_EXT_ZFH, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZFHMIN, value, RISCV_HWPROBE_EXT_ZFHMIN, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZFA, value, RISCV_HWPROBE_EXT_ZFA, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZICBOZ, value, RISCV_HWPROBE_EXT_ZICBOZ, KERNEL_HWPROBE_EXT);
    // The bit 36 is newer than the 6.6 uapi header (believed to need 6.8)
    setBitIf(d, cProcessorFeatures::RISCV_ZIHINTPAUSE, value, RISCV_HWPROBE_EXT_ZIHINTPAUSE, 608);
    setBitIf(d, cProcessorFeatures::RISCV_ZKT, value, RISCV_HWPROBE_EXT_ZKT, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVKT, value, RISCV_HWPROBE_EXT_ZVKT, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZIHINTNTL, value, RISCV_HWPROBE_EXT_ZIHINTNTL, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVFHMIN, value, RISCV_HWPROBE_EXT_ZVFHMIN, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZACAS, value, RISCV_HWPROBE_EXT_ZACAS, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVBB, value, RISCV_HWPROBE_EXT_ZVBB, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVBC, value, RISCV_HWPROBE_EXT_ZVBC, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVKNED, value, RISCV_HWPROBE_EXT_ZVKNED, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVKNHA, value, RISCV_HWPROBE_EXT_ZVKNHA, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVKNHB, value, RISCV_HWPROBE_EXT_ZVKNHB, KERNEL_HWPROBE_EXT);
    setBitIf(d, cProcessorFeatures::RISCV_ZVFH, value, RISCV_HWPROBE_EXT_ZVFH, KERNEL_HWPROBE_EXT);

    // No bit of this key is used for Zicbom, Zicntr, Zihpm and Zawrs, so they
    // have no source here (not detectable).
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
    detectRiscvBaseBehavior(detection);
    detectRiscvHwprobe(detection);
    if (detection.test(cProcessorFeatures::RISCV_V))
        detection.m_riscvVectorBytes = readRiscvVectorBytes();
#endif

    // The platforms without a source for a feature leave it unknown, so a
    // profile that needs it is UNKNOWN rather than NO.
}
