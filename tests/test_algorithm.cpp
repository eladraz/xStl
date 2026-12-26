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
 * test_algorithm.cpp
 *
 * Test t_sort (including the libstdc++ order of equal elements), t_stableSort
 * and the search helpers of utils/algorithm.h.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/array.h"
#include "xStl/utils/algorithm.h"
#include "xStl/utils/stableSort.h"
#include "../../xStl/tests/tests.h"

#include "xStl/data/graph.h"

class cTestAlgorithm : public cTestObject
{
public:
    // Sorted by key only; 'index' is the original position
    struct Item
    {
        uint32 key;
        uint32 index;
    };

    struct ByKey
    {
        bool operator () (const Item& a, const Item& b) const
        {
            return a.key < b.key;
        }
    };

    struct Greater
    {
        bool operator () (int a, int b) const { return a > b; }
    };

    // A deterministic generator (xorshift64), no dependency on the OS random
    static uint32 next(uint64& state)
    {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return static_cast<uint32>(state >> 11);
    }

    static void fillItems(cArray<Item>& items, uint count, uint32 range,
                          uint64 seed)
    {
        items.changeSize(count);
        for (uint i = 0; i < count; i++)
        {
            items[i].key = next(seed) % range;
            items[i].index = i;
        }
    }

    // Check that the items are ordered by key and form a permutation
    static void checkSorted(const cArray<Item>& items)
    {
        cArray<uint8> seen(items.getSize());
        for (uint i = 0; i < items.getSize(); i++)
            seen[i] = 0;
        for (uint i = 0; i < items.getSize(); i++)
        {
            if (i > 0)
            {
                TESTS_ASSERT(!(items[i].key < items[i - 1].key));
            }
            TESTS_ASSERT(items[i].index < items.getSize());
            TESTS_ASSERT_EQUAL(seen[items[i].index], 0);
            seen[items[i].index] = 1;
        }
    }

    // FNV-1a of the original indexes in the sorted order
    static uint64 orderHash(const cArray<Item>& items)
    {
        uint64 h = 1469598103934665603ULL;
        for (uint i = 0; i < items.getSize(); i++)
        {
            h ^= items[i].index;
            h *= 1099511628211ULL;
        }
        return h;
    }

    void test_sort_random()
    {
        static const uint sizes[] = {0, 1, 2, 3, 15, 16, 17, 32, 100, 1000, 5000};
        static const uint32 ranges[] = {1, 2, 7, 100, 1000000};
        for (uint s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++)
        {
            for (uint r = 0; r < sizeof(ranges) / sizeof(ranges[0]); r++)
            {
                cArray<Item> items;
                fillItems(items, sizes[s], ranges[r], 77 + s * 13 + r);
                t_sort(items.getBuffer(), items.getBuffer() + items.getSize(),
                       ByKey());
                checkSorted(items);
            }
        }
    }

    void test_sort_patterns()
    {
        const uint n = 3000;
        cArray<int> v(n);
        // Sorted, reverse, all-equal, organ pipe, sawtooth
        for (uint p = 0; p < 5; p++)
        {
            for (uint i = 0; i < n; i++)
            {
                switch (p)
                {
                case 0: v[i] = (int)i; break;
                case 1: v[i] = (int)(n - i); break;
                case 2: v[i] = 5; break;
                case 3: v[i] = (int)((i < n / 2) ? i : n - i); break;
                default: v[i] = (int)(i % 17); break;
                }
            }
            t_sort(v.getBuffer(), v.getBuffer() + n);
            TESTS_ASSERT(t_isSorted(v.getBuffer(), v.getBuffer() + n));
        }
        // Descending with a comparator
        for (uint i = 0; i < n; i++)
            v[i] = (int)(i * 7919 % 1009);
        t_sort(v.getBuffer(), v.getBuffer() + n, Greater());
        TESTS_ASSERT(t_isSorted(v.getBuffer(), v.getBuffer() + n, Greater()));
        TESTS_ASSERT(!t_isSorted(v.getBuffer(), v.getBuffer() + n));
    }

    // The heap sort fallback is reached by calling the loop with a small depth
    // limit. The golden hashes come from libstdc++'s __introsort_loop followed
    // by __final_insertion_sort on the same inputs (scratch program), so a
    // change of the heap tie order fails here.
    void test_sort_heap_fallback()
    {
        struct Golden { uint count; uint32 range; uint depth; uint64 hash; };
        static const Golden golden[] = {
            {500, 20, 0, 0x71e47b2994e9deebULL}, {500, 20, 1, 0x8630167f9fa7e301ULL},
            {500, 20, 2, 0x1735b8b0a6d6ad69ULL}, {2000, 7, 0, 0x551acf6934605417ULL},
            {2000, 7, 1, 0x7460045cabca3d0bULL}, {2000, 7, 2, 0x1bfd2a9396ce798dULL},
            {40, 3, 0, 0xf336553d70334a55ULL},   {40, 3, 1, 0x6b533ad61c700903ULL},
            {40, 3, 2, 0xd9e622631f3e39c9ULL},
        };
        for (uint g = 0; g < sizeof(golden) / sizeof(golden[0]); g++)
        {
            cArray<Item> items;
            fillItems(items, golden[g].count, golden[g].range,
                      1000 + (g / 3) * 10 + (g % 3));
            Item* b = items.getBuffer();
            cSortImpl<Item*, Item, ByKey>::introLoop(b, b + golden[g].count,
                                                     golden[g].depth, ByKey());
            cSortImpl<Item*, Item, ByKey>::finalInsertionSort(
                b, b + golden[g].count, ByKey());
            checkSorted(items);
            TESTS_ASSERT_EQUAL(orderHash(items), golden[g].hash);
        }
    }

    /*
     * The order of equal elements must be the one of libstdc++'s standard sort.
     * The hashes below were produced by the standard sort on the very same inputs (a
     * scratch program; the exhaustive differential proof is 10000 random
     * arrays, see the commit message of X36).
     */
    void test_sort_tie_order_golden()
    {
        struct Golden { uint count; uint32 range; uint64 hash; };
        static const Golden golden[] = {
            {1000, 3,     0xf26576b469c3382dULL}, {2000, 50,   0xb98f41b4e2592d39ULL},
            {5000, 1000,  0xeb6f9816aae732d1ULL}, {40, 2,      0x19d4497810aa63c3ULL},
            {17, 4,       0x71316a5e7ff47855ULL}, {300000, 64, 0x894a2b7cb9c364ffULL},
        };
        for (uint g = 0; g < sizeof(golden) / sizeof(golden[0]); g++)
        {
            cArray<Item> items;
            fillItems(items, golden[g].count, golden[g].range, 4242 + g);
            t_sort(items.getBuffer(), items.getBuffer() + items.getSize(),
                   ByKey());
            checkSorted(items);
            TESTS_ASSERT_EQUAL(orderHash(items), golden[g].hash);
        }
    }

    void test_sort_large()
    {
        const uint n = 1000000;
        cArray<uint32> v(n);
        uint64 seed = 31337;
        for (uint i = 0; i < n; i++)
            v[i] = next(seed);
        t_sort(v.getBuffer(), v.getBuffer() + n);
        TESTS_ASSERT(t_isSorted(v.getBuffer(), v.getBuffer() + n));
    }

    void test_stable_sort()
    {
        static const uint sizes[] = {0, 1, 2, 7, 8, 9, 16, 17, 100, 1023, 5000};
        for (uint s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++)
        {
            for (uint32 range = 1; range <= 1000; range *= 10)
            {
                cArray<Item> items;
                fillItems(items, sizes[s], range, 5 + s);
                t_stableSort(items.getBuffer(),
                             items.getBuffer() + items.getSize(), ByKey());
                checkSorted(items);
                // Stability: equal keys keep their original order
                for (uint i = 1; i < items.getSize(); i++)
                {
                    if (items[i].key == items[i - 1].key)
                    {
                        TESTS_ASSERT(items[i - 1].index < items[i].index);
                    }
                }
            }
        }
        cArray<int> v(10);
        for (uint i = 0; i < 10; i++)
            v[i] = (int)((i * 7) % 10);
        t_stableSort(v.getBuffer(), v.getBuffer() + 10);
        for (uint i = 0; i < 10; i++)
            TESTS_ASSERT_EQUAL(v[i], (int)i);
    }

#ifdef XSTL_HAS_CXX11
    // Move-only element: sorted by value
    class cMoveOnly
    {
    public:
        cMoveOnly() : m_value(0) {}
        explicit cMoveOnly(int value) : m_value(value) {}
        cMoveOnly(cMoveOnly&& o) noexcept : m_value(o.m_value) { o.m_value = -1; }
        cMoveOnly& operator = (cMoveOnly&& o) noexcept
        {
            m_value = o.m_value;
            o.m_value = -1;
            return *this;
        }
        cMoveOnly(const cMoveOnly&) = delete;
        cMoveOnly& operator = (const cMoveOnly&) = delete;
        int m_value;
    };

    void test_move_only_and_lambda()
    {
        const uint n = 2000;
        cMoveOnly* v = new cMoveOnly[n];
        uint64 seed = 9;
        for (uint i = 0; i < n; i++)
            v[i] = cMoveOnly((int)(next(seed) % 500));
        auto less = [](const cMoveOnly& a, const cMoveOnly& b)
                       { return a.m_value < b.m_value; };
        t_sort(v, v + n, less);
        for (uint i = 0; i < n; i++)
        {
            TESTS_ASSERT(v[i].m_value >= 0);
            if (i > 0) { TESTS_ASSERT(v[i - 1].m_value <= v[i].m_value); }
        }
        for (uint i = 0; i < n; i++)
            v[i] = cMoveOnly((int)(next(seed) % 500));
        t_stableSort(v, v + n, less);
        for (uint i = 1; i < n; i++)
        {
            TESTS_ASSERT(v[i].m_value >= 0);
            TESTS_ASSERT(v[i - 1].m_value <= v[i].m_value);
        }
        delete[] v;
    }
#endif

    void test_search()
    {
        const int data[] = {1, 2, 2, 2, 5, 7, 7, 9};
        const int* b = data;
        const int* e = data + 8;
        TESTS_ASSERT_EQUAL(t_lowerBound(b, e, 2) - b, 1);
        TESTS_ASSERT_EQUAL(t_upperBound(b, e, 2) - b, 4);
        TESTS_ASSERT_EQUAL(t_lowerBound(b, e, 0) - b, 0);
        TESTS_ASSERT_EQUAL(t_lowerBound(b, e, 10) - b, 8);
        TESTS_ASSERT_EQUAL(t_upperBound(b, e, 9) - b, 8);
        TESTS_ASSERT_EQUAL(t_lowerBound(b, e, 6) - b, 5);
        TESTS_ASSERT(t_binarySearch(b, e, 7));
        TESTS_ASSERT(!t_binarySearch(b, e, 6));
        TESTS_ASSERT(!t_binarySearch(b, b, 6));
        cDualElement<const int*, const int*> r = t_equalRange(b, e, 7);
        TESTS_ASSERT_EQUAL(r.m_a - b, 5);
        TESTS_ASSERT_EQUAL(r.m_b - b, 7);
        r = t_equalRange(b, e, 3);
        TESTS_ASSERT(r.m_a == r.m_b);
        // Every boundary of a bigger range, against a linear scan
        cArray<int> big(300);
        for (uint i = 0; i < 300; i++)
            big[i] = (int)(i / 3) * 2;
        for (int value = -1; value < 205; value++)
        {
            int lo = 0;
            while (lo < 300 && big[lo] < value) lo++;
            int hi = lo;
            while (hi < 300 && big[hi] == value) hi++;
            TESTS_ASSERT_EQUAL(t_lowerBound(big.getBuffer(), big.getBuffer() + 300, value) - big.getBuffer(), lo);
            TESTS_ASSERT_EQUAL(t_upperBound(big.getBuffer(), big.getBuffer() + 300, value) - big.getBuffer(), hi);
        }
        // A descending range with a comparator
        const int desc[] = {9, 7, 7, 3, 1};
        TESTS_ASSERT_EQUAL(t_lowerBound(desc, desc + 5, 7, Greater()) - desc, 1);
        TESTS_ASSERT_EQUAL(t_upperBound(desc, desc + 5, 7, Greater()) - desc, 3);
    }

    void test_unique_search_equal()
    {
        int a[] = {1, 1, 2, 2, 2, 3, 1, 1, 4};
        int* end = t_unique(a, a + 9);
        TESTS_ASSERT_EQUAL(end - a, 5);
        const int want[] = {1, 2, 3, 1, 4};
        TESTS_ASSERT(t_equal(a, end, want));
        int one[] = {7};
        TESTS_ASSERT_EQUAL(t_unique(one, one + 1) - one, 1);
        TESTS_ASSERT(t_unique(one, one) == one);
        int same[] = {4, 4, 4};
        TESTS_ASSERT_EQUAL(t_unique(same, same + 3) - same, 1);

        const int hay[] = {1, 2, 3, 1, 2, 3, 4};
        const int pat[] = {2, 3, 4};
        const int none[] = {3, 4, 5};
        TESTS_ASSERT_EQUAL(t_search(hay, hay + 7, pat, pat + 3) - hay, 4);
        TESTS_ASSERT(t_search(hay, hay + 7, none, none + 3) == hay + 7);
        TESTS_ASSERT(t_search(hay, hay + 7, pat, pat) == hay);
        TESTS_ASSERT(t_search(hay, hay + 2, pat, pat + 3) == hay + 2);
        TESTS_ASSERT(t_equal(hay, hay, none));
        TESTS_ASSERT(!t_equal(hay, hay + 3, none));
        TESTS_ASSERT(t_isSorted(hay, hay));
    }

    void test_graph_copy()
    {
        cGraph<int, int> graph(4);
        graph.addNode(1, 10);
        graph.addNode(2, 20);
        graph.connectNodes(1, 2);
        const cGraph<int, int>& source = graph;
        cGraph<int, int> copy(source);
        TESTS_ASSERT(*copy.getNode(1)->getNeighbors().begin() == copy.getNode(2));
        graph = copy;
        TESTS_ASSERT(*graph.getNode(2)->getNeighbors().begin() == graph.getNode(1));
    }

    virtual void test()
    {
        test_graph_copy();
        test_sort_random();
        test_sort_patterns();
        test_sort_heap_fallback();
        test_sort_tie_order_golden();
        test_sort_large();
        test_stable_sort();
#ifdef XSTL_HAS_CXX11
        test_move_only_and_lambda();
#endif
        test_search();
        test_unique_search_equal();
    }

    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestAlgorithm g_globalTestAlgorithm;
