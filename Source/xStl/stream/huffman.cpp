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

/**
 * @file huffman.cpp
 * @brief Construct canonical Huffman tables.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/stream/huffman.h"

void cHuffman::reset()
{
    m_valid = m_constant = false;
    m_depth = 0;
    for (uint32 n = 0; n <= 16; ++n) m_count[n] = 0;
}

int32 cHuffman::assign()
{
    uint32 first = 0, offset = 0;
    for (uint32 n = 1; n <= 16; ++n)
    {
        first <<= 1;
        m_first[n] = first;
        m_offset[n] = offset;
        first += m_count[n];
        offset += m_count[n];
        if (first > (1u << n)) return -1;
        if (m_count[n]) m_depth = n;
    }
    return (int32)(65536 - first);
}

bool cHuffman::build(const uint8* lengths, uint32 size, Policy policy)
{
    reset();
    if (!lengths || size > 65536) return false;
    uint32 used = 0;
    for (uint32 i = 0; i < size; ++i)
    {
        if (lengths[i] > 15) return false;
        if (lengths[i]) { ++m_count[lengths[i]]; ++used; }
    }
    int32 available = assign();
    if (available < 0) return false;
    if (available > 0 && !(policy == ALLOW_EMPTY && !used))
    {
        if (policy == COMPLETE || used != 1 || !m_count[1]) return false;
        m_constant = policy == CONSTANT;
    }
    m_symbols.changeSize(used);
    uint32 next[16];
    for (uint32 n = 1; n <= 15; ++n) next[n] = m_offset[n];
    for (uint32 i = 0; i < size; ++i)
        if (lengths[i]) m_symbols[next[lengths[i]]++] = (uint16)i;
    m_valid = true;
    return true;
}

bool cHuffman::buildOrdered(const uint8* counts, const uint8* values, uint32 size)
{
    reset();
    if (!counts || !values || !size || size > 256) return false;
    uint32 total = 0;
    for (uint32 i = 0; i < 16; ++i)
    {
        m_count[i+1] = counts[i];
        total += counts[i];
    }
    if (total != size || assign() <= 0) return false;
    m_symbols.changeSize(size);
    for (uint32 i = 0; i < size; ++i) m_symbols[i] = values[i];
    m_valid = true;
    return true;
}
