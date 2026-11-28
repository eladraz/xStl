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
 * test_mersenneTwister.cpp
 *
 * Known answers of cMersenneTwister32/64 against the C++ standard library's mt19937/mt19937_64.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/array.h"
#include "xStl/enc/random/mersenneTwister.h"
#include "tests.h"

class cTestMersenneTwister : public cTestObject
{
public:
    template <class G>
    static uint64 checksum(G& g, const uint64* first, unsigned int firstCount)
    {
        uint64 sum = 0;
        for (unsigned int i = 0; i < 1000000; i++)
        {
            uint64 v = (uint64)g();
            if (i < firstCount) { TESTS_ASSERT_EQUAL(v, first[i]); }
            sum += v;
        }
        return sum;
    }

    virtual void test()
    {
        // The C++ standard requires these 10000th values.
        cMersenneTwister32 d32;
        cMersenneTwister64 d64;
        uint32 v32 = 0;
        uint64 v64 = 0;
        for (unsigned int i = 0; i < 10000; i++) { v32 = d32.next(); v64 = d64.next(); }
        TESTS_ASSERT_EQUAL(v32, 4123659995u);
        TESTS_ASSERT_EQUAL(v64, 9981545732273789042ull);

        // reforge TestGuestHeap seeds (values from the C++ standard library's mt19937[_64]).
        const uint64 a32[5] = { 2827249447ull, 218293535ull, 3220741841ull,
                                3738213998ull, 48632400ull };
        cMersenneTwister32 g32(20261119u);
        TESTS_ASSERT_EQUAL(checksum(g32, a32, 5), 2145254644634598ull);

        const uint64 a64[5] = { 1884851696529533313ull, 5396502627031729625ull,
                                17626796818711171758ull, 12308235250929784011ull,
                                15638138037076349357ull };
        cMersenneTwister64 g64(0x26b);
        TESTS_ASSERT_EQUAL(checksum(g64, a64, 5), 8327912890674785969ull);

        // Edge seeds, default seed, and re-seeding.
        const uint64 z32[5] = { 2357136044ull, 2546248239ull, 3071714933ull,
                                3626093760ull, 2588848963ull };
        cMersenneTwister32 s32(0);
        TESTS_ASSERT_EQUAL(checksum(s32, z32, 5), 2147988759967286ull);
        const uint64 m32[5] = { 419326371ull, 479346978ull, 3918654476ull,
                                2416749639ull, 3388880820ull };
        s32.seed(0xffffffffu);
        TESTS_ASSERT_EQUAL(checksum(s32, m32, 5), 2144849906449819ull);
        const uint64 df32[5] = { 3499211612ull, 581869302ull, 3890346734ull,
                                 3586334585ull, 545404204ull };
        s32.seed(5489u);
        TESTS_ASSERT_EQUAL(checksum(s32, df32, 5), 2147597418388817ull);

        const uint64 z64[5] = { 2947667278772165694ull, 18301848765998365067ull,
                                729919693006235833ull, 11021831128136023278ull,
                                10003392056472839596ull };
        cMersenneTwister64 s64(0);
        TESTS_ASSERT_EQUAL(checksum(s64, z64, 5), 12798603683664099077ull);
        const uint64 m64[5] = { 478026398904862820ull, 13243134898385798468ull,
                                709236020254955927ull, 9482188692832154854ull,
                                17279096482229114326ull };
        s64.seed(~(uint64)0);
        TESTS_ASSERT_EQUAL(checksum(s64, m64, 5), 3392565342503543660ull);
        const uint64 df64[5] = { 14514284786278117030ull, 4620546740167642908ull,
                                 13109570281517897720ull, 17462938647148434322ull,
                                 355488278567739596ull };
        s64.seed(5489u);
        TESTS_ASSERT_EQUAL(checksum(s64, df64, 5), 16783389707311487893ull);

        // operator() is next().
        cMersenneTwister32 o1(7), o2(7);
        TESTS_ASSERT_EQUAL(o1(), o2.next());

        // generateRandom() through cRandom: little endian outputs, the tail of
        // the last output dropped, and the generator advanced past it.
        {
            cMersenneTwister32 ref32(7), gen32(7);
            cRandom& rnd = gen32;
            cBuffer out;
            rnd.generateRandom(7, out);
            TESTS_ASSERT_EQUAL(out.getSize(), 7U);
            uint32 a = ref32.next(), b = ref32.next();
            for (uint i = 0; i < 4; i++)
                TESTS_ASSERT_EQUAL((uint)out[i], (uint)((a >> (8 * i)) & 0xff));
            for (uint i = 0; i < 3; i++)
                TESTS_ASSERT_EQUAL((uint)out[4 + i], (uint)((b >> (8 * i)) & 0xff));
            TESTS_ASSERT_EQUAL(gen32.next(), ref32.next());
        }
        {
            cMersenneTwister64 ref64(0x26b), gen64(0x26b);
            cRandom& rnd = gen64;
            cBuffer out;
            rnd.generateRandom(19, out);
            TESTS_ASSERT_EQUAL(out.getSize(), 19U);
            for (uint w = 0; w < 3; w++)
            {
                uint64 v = ref64.next();
                for (uint i = 0; (i < 8) && (8 * w + i < 19); i++)
                    TESTS_ASSERT_EQUAL((uint)out[8 * w + i], (uint)((v >> (8 * i)) & 0xff));
            }
            TESTS_ASSERT_EQUAL(gen64.next(), ref64.next());
            rnd.generateRandom(0, out);
            TESTS_ASSERT_EQUAL(out.getSize(), 0U);
            TESTS_ASSERT_EQUAL(gen64.next(), ref64.next());
        }
    }

    virtual cString getName() { return __FILE__; }
};

cTestMersenneTwister g_globalTestMersenneTwister;
