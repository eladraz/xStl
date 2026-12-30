/*
 * Copyright (c) 2000-2026, Elad Raz. All rights reserved.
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
 * Neither the name of the copyright holder nor the names of its contributors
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

#ifndef __TBA_STL_STREAM_HUFFMAN_H
#define __TBA_STL_STREAM_HUFFMAN_H

/**
 * @addtogroup xstl_stream
 * @{
 */

/**
 * @file huffman.h
 * @brief Canonical Huffman symbol decoder.
 * @author Elad Raz
 */

#include "xStl/types.h"
#include "xStl/data/array.h"

/** @brief Decode canonical prefix codes without assuming byte packing or framing. */
class cHuffman
{
public:
    /** @brief Rules for alphabets described by code lengths of up to 15 bits. */
    enum Policy
    {
        COMPLETE, ///< Require a complete tree.
        SINGLE_BIT, ///< Also allow one symbol encoded with one bit.
        ALLOW_EMPTY, ///< Also allow an unused alphabet.
        CONSTANT ///< A single one-bit entry consumes no input.
    };

    /**
     * @brief Assign symbols in increasing length and then increasing index order.
     * @param lengths Code lengths indexed by symbol. Zero omits a symbol.
     * @param size Number of symbols, at most 65536.
     * @param policy Permitted empty or one-symbol cases.
     * @return True for a usable table under the selected policy.
     */
    bool build(const uint8* lengths, uint32 size, Policy policy = COMPLETE);

    /**
     * @brief Assign explicit byte symbols with the all-ones code reserved.
     * @param counts Sixteen counts for code lengths one through sixteen.
     * @param values Symbols already ordered by code length.
     * @param size Exact number of byte symbols, at most 256.
     * @return True for an incomplete, nonempty prefix code.
     */
    bool buildOrdered(const uint8* counts, const uint8* values, uint32 size);

    /** @brief Test whether the most recent table construction succeeded.
     * @return True if decode may be called.
     */
    bool valid() const { return m_valid; }

    /**
     * @brief Read one symbol, most significant code bit first.
     * @param reader Supplies readHuffmanBit() returning zero, one or a negative error.
     * @return The symbol or -1 on truncation, an unused code or an invalid table.
     */
    template<class Reader>
    int decode(Reader& reader) const
    {
        if (!m_valid) return -1;
        if (m_constant) return m_symbols[0];
        uint32 code = 0;
        for (uint32 n = 1; n <= m_depth; ++n)
        {
            int bit = reader.readHuffmanBit();
            if (bit < 0 || bit > 1) return -1;
            code = (code << 1) | (uint32)bit;
            uint32 index = code - m_first[n];
            if (index < m_count[n]) return m_symbols[m_offset[n] + index];
        }
        return -1;
    }

private:
    /** @brief Invalidate old symbols and reset the length histogram. */
    void reset();
    /** @brief Compute the first code and symbol offset at each length. */
    int32 assign();
    uint32 m_count[17]; ///< Codes of each length.
    uint32 m_first[17]; ///< First canonical code of each length.
    uint32 m_offset[17]; ///< Start of each length in the ordered symbol array.
    cArray<uint16> m_symbols; ///< Symbol indices in canonical order.
    uint32 m_depth = 0; ///< Longest populated code.
    bool m_constant = false; ///< Single symbol without a bit on the wire.
    bool m_valid = false; ///< Cleared before every build.
};

/** @} */
#endif // __TBA_STL_STREAM_HUFFMAN_H
