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
 * Windows implementation of the platform part of cProcessorFeatures. The ARM64
 * features come from IsProcessorFeaturePresent. The x86 features come from
 * CPUID and XGETBV, in x86ProcessorFeatures.cpp. Windows has no API for the
 * ARM64 FP16 feature, the ARM64 SVE vector length, the ARM32 features, or
 * RISC-V, so those report false here.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"
#include "../processorFeaturesDetail.h"

#include <windows.h>

#if defined(_M_ARM64)
    // Feature numbers of IsProcessorFeaturePresent, as in winnt.h. Defined
    // here for SDKs that predate them. Only the ones listed are used.
    #ifndef PF_ARM_V8_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V8_INSTRUCTIONS_AVAILABLE 29
    #endif
    #ifndef PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE 30
    #endif
    #ifndef PF_ARM_V8_CRC32_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V8_CRC32_INSTRUCTIONS_AVAILABLE 31
    #endif
    #ifndef PF_ARM_V81_ATOMIC_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V81_ATOMIC_INSTRUCTIONS_AVAILABLE 34
    #endif
    #ifndef PF_ARM_V82_DP_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V82_DP_INSTRUCTIONS_AVAILABLE 43
    #endif
    #ifndef PF_ARM_V83_JSCVT_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V83_JSCVT_INSTRUCTIONS_AVAILABLE 44
    #endif
    #ifndef PF_ARM_V83_LRCPC_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_V83_LRCPC_INSTRUCTIONS_AVAILABLE 45
    #endif
    #ifndef PF_ARM_SVE_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_SVE_INSTRUCTIONS_AVAILABLE 46
    #endif
    #ifndef PF_ARM_SVE2_INSTRUCTIONS_AVAILABLE
        #define PF_ARM_SVE2_INSTRUCTIONS_AVAILABLE 47
    #endif
#endif

namespace {

#if defined(_M_ARM64)
// Asks IsProcessorFeaturePresent for one feature number
bool isFeaturePresent(DWORD feature)
{
    return IsProcessorFeaturePresent(feature) != FALSE;
}

// Detects the AArch64 features that the Windows API names. The crypto flag
// covers the AES, PMULL, SHA1 and SHA2 instructions of the crypto extension.
// The ARMv8 flag is used for the floating-point and Advanced SIMD features,
// which the AArch64 profile of ARMv8 makes mandatory. The other features
// (FP16, SHA3, SHA512, SM3, SM4, BF16, I8MM, BTI, MTE, PAuth, DPB, RNG,
// SB, SSBS, SME, and the SVE ones except SVE and SVE2) have no flag in this
// API, so they have no source here and are not detectable.
void detectArm64Windows(cProcessorDetection& d)
{
    d.setIf(cProcessorFeatures::ARM64_FP, isFeaturePresent(PF_ARM_V8_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_ASIMD, isFeaturePresent(PF_ARM_V8_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_ATOMICS, isFeaturePresent(PF_ARM_V81_ATOMIC_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_RCPC, isFeaturePresent(PF_ARM_V83_LRCPC_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_DOTPROD, isFeaturePresent(PF_ARM_V82_DP_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_JSCVT, isFeaturePresent(PF_ARM_V83_JSCVT_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_AES, isFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_PMULL, isFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_SHA1, isFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_SHA2, isFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_CRC32, isFeaturePresent(PF_ARM_V8_CRC32_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_SVE, isFeaturePresent(PF_ARM_SVE_INSTRUCTIONS_AVAILABLE));
    d.setIf(cProcessorFeatures::ARM64_SVE2, isFeaturePresent(PF_ARM_SVE2_INSTRUCTIONS_AVAILABLE));
    // The SVE vector length has no API here, so m_sveBytes stays 0
}
#endif

} // anonymous namespace

void detectHostProcessorFeatures(cProcessorDetection& detection)
{
#if defined(XSTL_PF_X86_HOST)
    detectX86ProcessorFeatures(detection);
#endif

#if defined(_M_ARM64)
    detectArm64Windows(detection);
#endif

    // ARM32 and RISC-V have no Windows host in this build; ARM64 FP16 has no
    // API, so it is left false.
}

#endif // WIN32
