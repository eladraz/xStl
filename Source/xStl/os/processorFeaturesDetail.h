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

#ifndef __TBA_STL_OS_PROCESSORFEATURESDETAIL_H
#define __TBA_STL_OS_PROCESSORFEATURESDETAIL_H

/*
 * processorFeaturesDetail.h
 *
 * Internal declarations shared by the files that implement cProcessorFeatures.
 * Not part of the public API.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/os/processorFeatures.h"

// The x86 family is detected by the same code on every platform
#if defined(__i386__) || defined(__x86_64__) || defined(_M_IX86) || defined(_M_X64)
    #define XSTL_PF_X86_HOST 1
#endif

/**
 * @brief The detected features of the host, as a bitset of the feature enum.
 *
 * @details The bits are stored in plain 64 bit words. A second bitset marks
 *    the features that the platform had a source for, so that a feature
 *    without a source can be told apart from a feature the host lacks. The
 *    size values are the SVE vector length of ARM64 and the RISC-V vector
 *    length in bytes.
 */
class cProcessorDetection {
public:
    /** Number of 64 bit words that hold one bit for each feature. */
    enum {
        FEATURE_WORDS = ((cProcessorFeatures::ARM64_FHM + 1) + 63) / 64
    };

    /** Creates an empty detection: no feature and no vector length. */
    cProcessorDetection()
        : m_sveBytes(0), m_riscvVectorBytes(0)
    {
        for (int i = 0; i < FEATURE_WORDS; i++)
        {
            m_bits[i] = 0;
            m_known[i] = 0;
        }
    }

    /**
     * Records the result of one feature, and marks it known. Call it only when
     * the platform has a source for the feature on this host: a feature that
     * is never recorded stays unknown, which the profiles report as UNKNOWN.
     * @a value is true when the host implements the feature.
     */
    void setIf(cProcessorFeatures::Feature feature, bool value)
    {
        const uint word = (uint)feature / 64;
        const uint64 mask = (uint64)1 << ((uint)feature % 64);
        m_known[word] |= mask;
        if (value)
            m_bits[word] |= mask;
    }

    /** True if the feature is marked as implemented by the host. */
    bool test(cProcessorFeatures::Feature feature) const
    {
        return ((m_bits[(uint)feature / 64] >> ((uint)feature % 64)) & 1) != 0;
    }

    /** True if the platform had a source for the feature. */
    bool isKnown(cProcessorFeatures::Feature feature) const
    {
        return ((m_known[(uint)feature / 64] >> ((uint)feature % 64)) & 1) != 0;
    }

    /** The bitset, one bit per feature. */
    uint64 m_bits[FEATURE_WORDS];
    /** The bitset of the features that had a source, one bit per feature. */
    uint64 m_known[FEATURE_WORDS];
    /** The SVE vector length in bytes, 0 if there is no SVE. */
    uint m_sveBytes;
    /** The RISC-V vector register length in bytes, 0 if there is no V extension. */
    uint m_riscvVectorBytes;
};

/**
 * @brief Detects the features of the host, for the platform of this build.
 *
 * @details Defined by the platform file (unixProcessorFeatures.cpp or
 *    winProcessorFeatures.cpp). It is called once per process.
 *
 * @param detection Receives the detected features. It starts empty.
 */
void detectHostProcessorFeatures(cProcessorDetection& detection);

#if defined(XSTL_PF_X86_HOST)
/**
 * @brief Detects the x86 features with CPUID and XGETBV.
 *
 * @details Defined by x86ProcessorFeatures.cpp, which is compiled on x86 and
 *    x86-64 only. It sets the x86 bits of @a detection and leaves the others
 *    alone.
 *
 * @param detection The detection to fill.
 */
void detectX86ProcessorFeatures(cProcessorDetection& detection);
#endif

#endif // __TBA_STL_OS_PROCESSORFEATURESDETAIL_H
