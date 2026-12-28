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
 *    such a state must check that separately.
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
 */
class cProcessorFeatures {
public:
    /** The features that can be queried. */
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
        X86_POPCNT
    };

    /**
     * @brief Report whether the host processor implements a feature.
     *
     * @param feature The feature to query. Values outside the enumeration are
     *    not supported.
     * @return true if the feature is implemented by the processor this process
     *    runs on, false otherwise (including an unknown value, or a feature of
     *    another architecture). The Windows ARM64 build has no API for
     *    ARM64_FP16, so it reports false there. On x86, X86_FMA3 also requires
     *    that the operating system saves the AVX state.
     */
    static bool isSupported(Feature feature);
};

/** @} */
#endif // __TBA_STL_OS_PROCESSORFEATURES_H
