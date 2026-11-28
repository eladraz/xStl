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
 * test_treeMap.cpp
 *
 * Test the cTreeMap and cTreeSet classes (and the cDualElement order).
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "xStl/types.h"
#include "xStl/data/list.h"
#include "xStl/data/array.h"
#include "xStl/data/string.h"
#include "xStl/data/dualElement.h"
#include "xStl/data/treeMap.h"
#include "xStl/data/treeSet.h"
#include "xStl/except/trace.h"
#include "../../xStl/tests/tests.h"

#define T(c) do { bool ok_ = (c); if (!ok_) { fprintf(stderr, "test_treeMap.cpp:%d: %s\n", __LINE__, #c); } TESTS_ASSERT(ok_); } while (0)

/// The test-only invariant checker (friend of cTreeMap)
struct cTreeMapChecker
{
    // Returns the black height, or -1 if a property is violated
    template <class N, class Less>
    static int walk(const N* n, const N* parent, const Less& less,
                    const N* lo, const N* hi, uint& count)
    {
        if (n == NULL)
            return 1;
        if (n->m_parent != parent)
            return -1;
        if ((lo != NULL) && !less(lo->m_key, n->m_key))
            return -1;
        if ((hi != NULL) && !less(n->m_key, hi->m_key))
            return -1;
        if (n->m_red && (((n->m_left != NULL) && n->m_left->m_red) ||
                         ((n->m_right != NULL) && n->m_right->m_red)))
            return -1;
        count++;
        int l = walk(n->m_left, n, less, lo, n, count);
        int r = walk(n->m_right, n, less, n, hi, count);
        if ((l < 0) || (r < 0) || (l != r))
            return -1;
        return l + (n->m_red ? 0 : 1);
    }

    template <class M>
    static bool check(const M& m)
    {
        if ((m.m_root != NULL) && m.m_root->m_red)
            return false;
        uint count = 0;
        typename M::Node* none = NULL;
        if (walk(m.m_root, none, typename M::LessType(), none, none, count) < 0)
            return false;
        return count == m.m_count;
    }
};

static bool inv(const cTreeMap<uint64, uint64>& m)
{
    return cTreeMapChecker::check(m);
}

/// A move-only value which counts its live instances
class cMoveOnly
{
public:
    static int s_live;
    explicit cMoveOnly(int v = 0) : m_v(new int(v)) { s_live++; }
    cMoveOnly(cMoveOnly&& o) noexcept : m_v(o.m_v) { o.m_v = NULL; s_live++; }
    cMoveOnly& operator = (cMoveOnly&& o) noexcept
    {
        if (this != &o) { delete m_v; m_v = o.m_v; o.m_v = NULL; }
        return *this;
    }
    ~cMoveOnly() { delete m_v; s_live--; }
    int get() const { return m_v == NULL ? -1 : *m_v; }
private:
    cMoveOnly(const cMoveOnly&);
    cMoveOnly& operator = (const cMoveOnly&);
    int* m_v;
};
int cMoveOnly::s_live = 0;

/// A copyable type whose copy throws when the countdown reaches zero
class cThrowCopy
{
public:
    static int s_live;
    static int s_countdown; // < 0: never throw
    explicit cThrowCopy(int v = 0) : m_v(v) { s_live++; }
    cThrowCopy(const cThrowCopy& o) : m_v(o.m_v)
    {
        if ((s_countdown >= 0) && (s_countdown-- == 0))
            XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
        s_live++;
    }
    cThrowCopy& operator = (const cThrowCopy& o) { m_v = o.m_v; return *this; }
    ~cThrowCopy() { s_live--; }
    bool operator < (const cThrowCopy& o) const { return m_v < o.m_v; }
    int m_v;
};
int cThrowCopy::s_live = 0;
int cThrowCopy::s_countdown = -1;

struct cDescending
{
    bool operator () (const uint64& a, const uint64& b) const { return b < a; }
};

class cTestTreeMap : public cTestObject
{
public:
    static uint64 rnd(uint64& s)
    {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }

    void test_basic()
    {
        cTreeMap<int, int> m;
        T(m.isEmpty() && m.getSize() == 0 && m.begin() == m.end());
        T(m.lookup(1) == NULL && !m.hasKey(1));
        m.append(5, 50);
        m.append(1, 10);
        m.append(9, 90);
        T(m.getSize() == 3 && m[5] == 50 && m[1] == 10 && m[9] == 90);
        TESTS_EXCEPTION(m[2]);
        TESTS_EXCEPTION(m.append(5, 1));
        TESTS_EXCEPTION(m.remove(7));
        T(m.getSize() == 3);
        T(m.getOrAppend(7) == 0 && m.getSize() == 4);
        m.getOrAppend(7) = 70;
        T(m[7] == 70 && m.getSize() == 4);
        *m.lookup(1) = 11;
        T(m[1] == 11);
        cList<int> k = m.keys();
        T(k.length() == 4 && *k.begin() == 1);
        const cTreeMap<int, int>& c = m;
        T(c[9] == 90 && c.lookup(9) != NULL && c.lookup(8) == NULL);
        cTreeMap<int, int>::const_iterator ci = c.begin();
        int expect[4] = {1, 5, 7, 9};
        for (int i = 0; i < 4; i++, ++ci)
            T(ci.getKey() == expect[i]);
        T(ci == c.end());
        // end() is decrementable, reverse walk
        cTreeMap<int, int>::iterator it = m.end();
        for (int i = 3; i >= 0; i--)
        {
            --it;
            T(it.getKey() == expect[i]);
        }
        it++;
        T(it.getKey() == 5);
        // iterator -> const_iterator
        cTreeMap<int, int>::const_iterator cc = m.find(7);
        T(cc.getValue() == 70 && m.find(8) == m.end());
        m.remove(5);
        T(!m.hasKey(5) && m.getSize() == 3);
        m.removeAll();
        T(m.isEmpty() && m.begin() == m.end());
        // end() of an empty map
        cTreeMap<int, int>::iterator e = m.end();
        e.prev();
        T(e == m.end());
    }

    void test_random()
    {
        enum { SPACE = 200000, OPS = 300000 };
        cTreeMap<uint64, uint64> m;
        static unsigned char present[SPACE];
        static uint64 val[SPACE];
        memset(present, 0, sizeof(present));
        uint64 s = 88172645463325252ULL;
        uint count = 0;
        for (int i = 0; i < OPS; i++)
        {
            uint64 k = rnd(s) % SPACE;
            if (rnd(s) % 3 != 0)
            {
                if (!present[k])
                {
                    m.append(k, k * 7 + 1);
                    present[k] = 1;
                    val[k] = k * 7 + 1;
                    count++;
                } else
                {
                    T(m[k] == val[k]);
                }
            } else if (present[k])
            {
                m.remove(k);
                present[k] = 0;
                count--;
            } else
            {
                T(m.lookup(k) == NULL);
            }
            if ((i % 20000) == 0)
                T(inv(m) && m.getSize() == count);
        }
        T(inv(m) && m.getSize() == count);
        // in-order iteration equals the sorted reference
        cTreeMap<uint64, uint64>::iterator it = m.begin();
        uint seen = 0;
        for (uint64 k = 0; k < SPACE; k++)
        {
            if (!present[k])
                continue;
            T(it != m.end() && it.getKey() == k && it.getValue() == val[k]);
            ++it;
            seen++;
        }
        T(it == m.end() && seen == count);
        // remove through iterators until empty, checking the invariants
        uint n = 0;
        for (it = m.begin(); it != m.end(); )
        {
            uint64 k = it.getKey();
            if ((k & 1) == 0)
                m.remove(it);
            else
                ++it;
            if ((++n % 5000) == 0)
                T(inv(m));
        }
        T(inv(m));
        for (it = m.begin(); it != m.end(); ++it)
            T((it.getKey() & 1) == 1);
        while (!m.isEmpty())
        {
            it = m.begin();
            m.remove(it);
            if ((m.getSize() % 4000) == 0)
                T(inv(m));
        }
        T(inv(m) && m.isEmpty());
    }

    void test_bounds()
    {
        cTreeMap<uint64, uint64> m;
        for (uint64 k = 10; k <= 2000; k += 10)
            m.append(k, k);
        T(inv(m));
        for (uint64 q = 0; q <= 2010; q++)
        {
            cTreeMap<uint64, uint64>::iterator lo = m.lowerBound(q);
            cTreeMap<uint64, uint64>::iterator up = m.upperBound(q);
            uint64 elo = ((q + 9) / 10) * 10;
            uint64 eup = ((q / 10) + 1) * 10;
            if (elo < 10) elo = 10;
            if (eup < 10) eup = 10;
            if (elo > 2000)
                T(lo == m.end());
            else
                T(lo != m.end() && lo.getKey() == elo);
            if (eup > 2000)
                T(up == m.end());
            else
                T(up != m.end() && up.getKey() == eup);
        }
        cTreeMap<uint64, uint64> empty;
        T(empty.lowerBound(1) == empty.end() && empty.upperBound(1) == empty.end());
        // descending comparator
        cTreeMap<uint64, int, cDescending> d;
        for (int k = 1; k <= 9; k++)
            d.append(k * 10, k);
        T(d.begin().getKey() == 90);
        T(d.lowerBound(55).getKey() == 50 && d.upperBound(50).getKey() == 40);
        T(d.lowerBound(5) == d.end() && d.upperBound(100).getKey() == 90);
        cList<uint64> k = d.keys();
        T(*k.begin() == 90);
    }

    void test_stability()
    {
        cTreeMap<uint64, uint64> m;
        uint64 s = 12345;
        enum { N = 2000 };
        cTreeMap<uint64, uint64>::iterator its[N];
        uint64* ptrs[N];
        for (int i = 0; i < N; i++)
        {
            m.append((uint64)i * 3, i);
            its[i] = m.find((uint64)i * 3);
            ptrs[i] = &its[i].getValue();
        }
        // erase two thirds, insert a lot of others; the survivors stay put
        for (int i = 0; i < N; i++)
            if ((i % 3) != 0)
                m.remove((uint64)i * 3);
        for (int i = 0; i < 5000; i++)
        {
            uint64 k = 100000 + rnd(s) % 100000;
            m.getOrAppend(k) = k;
        }
        T(inv(m));
        for (int i = 0; i < N; i += 3)
        {
            T(its[i].getKey() == (uint64)i * 3);
            T(its[i].getValue() == (uint64)i);
            T(m.lookup((uint64)i * 3) == ptrs[i]);
        }
        // the iterator of an erased neighbour moves on
        cTreeMap<uint64, uint64>::iterator a = m.find(0);
        ++a;
        T(a.getKey() == 9);
        m.remove(a);
        T(a.getKey() == 18 && !m.hasKey(9));
        T(its[0].getKey() == 0 && its[6].getKey() == 18);
    }

    void test_copy_move()
    {
        cTreeMap<uint64, uint64> a;
        for (uint64 k = 0; k < 1000; k++)
            a.append((k * 7919) % 1009, k);
        cTreeMap<uint64, uint64> b(a);
        T(inv(b) && b.getSize() == 1000);
        a.removeAll();
        T(b.getSize() == 1000 && inv(b));
        uint64 prev = 0; bool first = true;
        for (cTreeMap<uint64, uint64>::iterator i = b.begin(); i != b.end(); ++i)
        {
            T(first || prev < i.getKey());
            prev = i.getKey(); first = false;
        }
        a = b;
        T(a.getSize() == 1000 && inv(a));
        a[((uint64)7919 * 3) % 1009] = 12345;
        T(b[((uint64)7919 * 3) % 1009] == 3);
        a = a; // self assignment
        T(a.getSize() == 1000);
        cTreeMap<uint64, uint64> c(t_move(b));
        T(b.isEmpty() && c.getSize() == 1000 && inv(c) && inv(b));
        b = t_move(c);
        T(c.isEmpty() && b.getSize() == 1000);
        cTreeMap<uint64, uint64> d;
        d.append(1, 1);
        d.swap(b);
        T(d.getSize() == 1000 && b.getSize() == 1 && b[1] == 1 && inv(d));
    }

    void test_strings()
    {
        cTreeMap<cString, int> m;
        m.append(cString("pear"), 1);
        m.append(cString("apple"), 2);
        m.append(cString("fig"), 3);
        cTreeMap<cString, int>::iterator i = m.begin();
        T(i.getKey() == cString("apple"));
        ++i;
        T(i.getKey() == cString("fig"));
        ++i;
        T(i.getKey() == cString("pear"));
    }

    void test_set()
    {
        cTreeSet<uint64> s;
        T(s.isEmpty());
        TESTS_EXCEPTION(s.getFirst());
        T(s.add(5) && s.add(3) && s.add(8) && !s.add(5));
        T(s.getSize() == 3 && s.isIn(3) && !s.isIn(4));
        T(s.getFirst() == 3 && s.getLast() == 8);
        T(s.lowerBound(4).getKey() == 5 && s.upperBound(5).getKey() == 8);
        T(s.upperBound(8) == s.end());
        s.remove(3);
        TESTS_EXCEPTION(s.remove(3));
        T(s.getFirst() == 5);
        cTreeSet<uint64>::iterator it = s.find(5);
        s.remove(it);
        T(it.getKey() == 8 && s.getSize() == 1);
        cList<uint64> k = s.keys();
        T(k.length() == 1);
        s.removeAll();
        T(s.isEmpty());

        // best-fit free list: (size, address), smallest fit, lowest address
        typedef cDualElement<uint64, uint64> Blk;
        cTreeSet<Blk> free_;
        free_.add(Blk(64, 0x1000));
        free_.add(Blk(32, 0x3000));
        free_.add(Blk(32, 0x2000));
        free_.add(Blk(128, 0x500));
        free_.add(Blk(64, 0x800));
        cTreeSet<Blk>::iterator f = free_.lowerBound(Blk(33, 0));
        T(f.getKey() == Blk(64, 0x800));
        f = free_.lowerBound(Blk(32, 0));
        T(f.getKey() == Blk(32, 0x2000));
        free_.remove(f);
        T(f.getKey() == Blk(32, 0x3000));
        T(free_.lowerBound(Blk(129, 0)) == free_.end());
        T(free_.getLast() == Blk(128, 0x500));
        // the order operators
        T(Blk(1, 2) < Blk(1, 3) && Blk(1, 9) < Blk(2, 0) && !(Blk(2, 0) < Blk(1, 9)));
        T(Blk(1, 2) <= Blk(1, 2) && Blk(1, 2) >= Blk(1, 2) && !(Blk(1, 2) < Blk(1, 2)));
        T(Blk(2, 0) > Blk(1, 9) && !(Blk(1, 9) > Blk(2, 0)) && Blk(1, 3) > Blk(1, 2));
    }

    void test_moveonly()
    {
        {
            cTreeMap<uint64, cMoveOnly> m;
            m.append(2, cMoveOnly(20));
            m.append(1, cMoveOnly(10));
            cMoveOnly local(30);
            m.append(3, t_move(local));
            T(local.get() == -1);
            m.getOrAppend(4) = cMoveOnly(40);
            T(m.getSize() == 4 && m[1].get() == 10 && m[3].get() == 30 &&
              m[4].get() == 40);
            T(cMoveOnly::s_live == 4 + 1);
            cTreeMap<uint64, cMoveOnly> n(t_move(m));
            T(n.getSize() == 4 && m.isEmpty());
            n.remove(2);
            T(cMoveOnly::s_live == 3 + 1);
            T(n.begin().getValue().get() == 10);
        }
        T(cMoveOnly::s_live == 0);
    }

    void test_perf()
    {
        clock_t t0 = clock();
        cTreeMap<uint64, uint64> m;
        uint64 s = 99;
        for (int i = 0; i < 1000000; i++)
            m.getOrAppend(rnd(s)) = i;
        clock_t t1 = clock();
        T(m.getSize() > 999990 && inv(m));
        printf("cTreeMap: 10^6 random inserts in %.3f s\n",
               (double)(t1 - t0) / CLOCKS_PER_SEC);
    }

    void test_throwing_copy()
    {
        {
            cTreeMap<int, cThrowCopy> m;
            for (int i = 0; i < 50; i++)
                m.append(i, cThrowCopy(i));
            // append: the value copy throws, the map is unchanged
            cThrowCopy v(99);
            cThrowCopy::s_countdown = 0;
            TESTS_EXCEPTION(m.append(99, v));
            cThrowCopy::s_countdown = -1;
            T(m.getSize() == 50 && !m.hasKey(99));
            // copy construction fails at every position: nothing leaks
            int base = cThrowCopy::s_live;
            for (int n = 0; n < 50; n++)
            {
                cThrowCopy::s_countdown = n;
                bool threw = false;
                try { cTreeMap<int, cThrowCopy> c(m); }
                catch (cException&) { threw = true; }
                T(threw);
                cThrowCopy::s_countdown = -1;
                T(cThrowCopy::s_live == base);
            }
            // assignment fails: the target is intact
            cTreeMap<int, cThrowCopy> t;
            t.append(1000, cThrowCopy(1));
            cThrowCopy::s_countdown = 10;
            TESTS_EXCEPTION(t = m);
            cThrowCopy::s_countdown = -1;
            T(t.getSize() == 1 && t[1000].m_v == 1 && cThrowCopy::s_live == base + 1);
            t = m;
            T(t.getSize() == 50 && inv2(t));
        }
        T(cThrowCopy::s_live == 0);
        {
            // throwing key copy during append
            cTreeMap<cThrowCopy, int> m;
            for (int i = 0; i < 20; i++)
                m.append(cThrowCopy(i), i);
            cThrowCopy k(77);
            cThrowCopy::s_countdown = 0;
            TESTS_EXCEPTION(m.append(k, 1));
            cThrowCopy::s_countdown = -1;
            T(m.getSize() == 20 && !m.hasKey(k));
            cThrowCopy::s_countdown = 5;
            bool threw = false;
            try { cTreeMap<cThrowCopy, int> c(m); }
            catch (cException&) { threw = true; }
            T(threw);
            cThrowCopy::s_countdown = -1;
        }
        T(cThrowCopy::s_live == 0);
    }

    static bool inv2(const cTreeMap<int, cThrowCopy>& m)
    {
        return cTreeMapChecker::check(m);
    }

    virtual void test()
    {
        test_throwing_copy();
        test_basic();
        test_random();
        test_bounds();
        test_stability();
        test_copy_move();
        test_strings();
        test_set();
        test_moveonly();
        test_perf();
    }

    virtual cString getName() { return __FILE__; }
};

cTestTreeMap g_globalTestTreeMap;
