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

#ifndef __TBA_STL_ENCRYPTION_RANDOM_MERSENNETWISTER_H
#define __TBA_STL_ENCRYPTION_RANDOM_MERSENNETWISTER_H

/*
 * mersenneTwister.h
 *
 * Header-only MT19937 and MT19937-64 pseudo random generators, bit-identical
 * to the C++ standard library's mt19937 and mt19937_64 (same seeding, same output sequence).
 * These are deterministic and NOT cryptographically secure.
 *
 * Both derive from cRandom. generateRandom() emits the outputs as little
 * endian bytes; when 'length' is not a multiple of the output size, the
 * unused high bytes of the last output are dropped. next() and operator()
 * are not virtual, so the per-number calls stay inline.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/array.h"
#include "xStl/enc/random.h"

/*
 * 32 bit Mersenne twister (w=32, n=624, m=397, r=31).
 */
class cMersenneTwister32 : public cRandom
{
public:
    /* Default seed is the one of the C++ standard library's mt19937 */
    explicit cMersenneTwister32(uint32 seedValue = 5489u) { seed(seedValue); }

    /* Re-initialize the state from seedValue. */
    void seed(uint32 seedValue)
    {
        m_state[0] = seedValue;
        for (uint i = 1; i < N; i++)
        {
            m_state[i] = 1812433253u * (m_state[i - 1] ^ (m_state[i - 1] >> 30)) +
                         (uint32)i;
        }
        m_index = N;
    }

    /* Return the next 32 bit output. */
    uint32 next()
    {
        if (m_index >= N) twist();
        uint32 y = m_state[m_index++];
        y ^= (y >> 11);
        y ^= (y << 7) & 0x9d2c5680u;
        y ^= (y << 15) & 0xefc60000u;
        y ^= (y >> 18);
        return y;
    }

    uint32 operator()() { return next(); }

    /*
     * Fill 'output' with 'length' bytes: successive outputs, little endian.
     * Advances the generator by ceil(length / 4) outputs.
     */
    virtual void generateRandom(uint length, cBuffer& output)
    {
        output.changeSize(length, false);
        uint8* bytes = output.getBuffer();
        uint i = 0;
        while (i < length)
        {
            uint32 v = next();
            for (uint b = 0; (b < 4) && (i < length); b++, i++)
            {
                bytes[i] = (uint8)(v & 0xff);
                v >>= 8;
            }
        }
    }

private:
    enum { N = 624, M = 397 };

    void twist()
    {
        for (uint i = 0; i < N; i++)
        {
            uint32 y = (m_state[i] & 0x80000000u) |
                       (m_state[(i + 1) % N] & 0x7fffffffu);
            uint32 v = m_state[(i + M) % N] ^ (y >> 1);
            if (y & 1u) v ^= 0x9908b0dfu;
            m_state[i] = v;
        }
        m_index = 0;
    }

    uint32 m_state[N];
    uint m_index;
};

/*
 * 64 bit Mersenne twister (w=64, n=312, m=156, r=31).
 */
class cMersenneTwister64 : public cRandom
{
public:
    /* Default seed is the one of the C++ standard library's mt19937_64 */
    explicit cMersenneTwister64(uint64 seedValue = 5489u) { seed(seedValue); }

    /* Re-initialize the state from seedValue. */
    void seed(uint64 seedValue)
    {
        m_state[0] = seedValue;
        for (uint i = 1; i < N; i++)
        {
            m_state[i] = ((uint64)6364136223846793005ull) *
                             (m_state[i - 1] ^ (m_state[i - 1] >> 62)) +
                         (uint64)i;
        }
        m_index = N;
    }

    /* Return the next 64 bit output. */
    uint64 next()
    {
        if (m_index >= N) twist();
        uint64 y = m_state[m_index++];
        y ^= (y >> 29) & 0x5555555555555555ull;
        y ^= (y << 17) & 0x71d67fffeda60000ull;
        y ^= (y << 37) & 0xfff7eee000000000ull;
        y ^= (y >> 43);
        return y;
    }

    uint64 operator()() { return next(); }

    /*
     * Fill 'output' with 'length' bytes: successive outputs, little endian.
     * Advances the generator by ceil(length / 8) outputs.
     */
    virtual void generateRandom(uint length, cBuffer& output)
    {
        output.changeSize(length, false);
        uint8* bytes = output.getBuffer();
        uint i = 0;
        while (i < length)
        {
            uint64 v = next();
            for (uint b = 0; (b < 8) && (i < length); b++, i++)
            {
                bytes[i] = (uint8)(v & 0xff);
                v >>= 8;
            }
        }
    }

private:
    enum { N = 312, M = 156 };

    void twist()
    {
        for (uint i = 0; i < N; i++)
        {
            uint64 y = (m_state[i] & 0xffffffff80000000ull) |
                       (m_state[(i + 1) % N] & 0x7fffffffull);
            uint64 v = m_state[(i + M) % N] ^ (y >> 1);
            if (y & 1u) v ^= 0xb5026f5aa96619e9ull;
            m_state[i] = v;
        }
        m_index = 0;
    }

    uint64 m_state[N];
    uint m_index;
};

#endif // __TBA_STL_ENCRYPTION_RANDOM_MERSENNETWISTER_H
