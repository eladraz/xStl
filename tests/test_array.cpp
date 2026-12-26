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
 * test_array.cpp
 *
 * Test the template cArray class.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/array.h"
#include "xStl/data/sarray.h"
#include "xStl/data/smartptr.h"
#include "xStl/stream/memoryStream.h"
#include "xStl/os/os.h"
#include "xStl/os/osrand.h"
#include "../../xStl/tests/tests.h"

#ifdef XSTL_WINDOWS
// We use a "do {} while(false)" on purpose below.
#pragma warning (disable:4127)
#endif

// For the constructor and destructor test
// Copy constructor and operator=.
enum ActionList {
    EMPTY,
    CONSTRUCTOR,
    DESTRUCTOR,
    COPYCONSTRUCTOR,
    OPERATOREQUAL
};

static unsigned int lastAction = EMPTY;
static unsigned int constructorCounter = 0;
static unsigned int destructorCounter = 0;
static unsigned int lastPutValue = 0;
class TESTARRAY
{
public:
    TESTARRAY()  {
        lastAction = CONSTRUCTOR; constructorCounter++; m_global = lastPutValue;
    }
    ~TESTARRAY() { lastAction = DESTRUCTOR; destructorCounter++; }
    TESTARRAY(const TESTARRAY&) { lastAction = COPYCONSTRUCTOR; }
    TESTARRAY& operator=(const TESTARRAY&) { lastAction = OPERATOREQUAL; return *this; }

    unsigned int m_global;
};


class cTestArray : public cTestObject
{
private:
    void reset_testarray()
    {
        lastAction = EMPTY;
        constructorCounter = 0;
        destructorCounter = 0;
    }
    void test_reset_testarray()
    {
        TESTS_ASSERT_EQUAL(constructorCounter, 0);
        TESTS_ASSERT_EQUAL(destructorCounter, 0);
        TESTS_ASSERT_EQUAL(lastAction, EMPTY);
    }

public:
    // Make sure that all object constructor and destructor are called.
    void test_constructors_array()
    {
        test_reset_testarray();
        for (unsigned int i = 0; i < 200; i++)
        {
            unsigned int nObjects = 0;
            do {
                cArray<TESTARRAY> list;
                TESTS_ASSERT_EQUAL(lastAction, EMPTY);
                nObjects = (cOSRand::rand() % 200) + 1; // At least one object
                list.changeSize(nObjects);
                TESTS_ASSERT_EQUAL(lastAction, CONSTRUCTOR);
                TESTS_ASSERT_EQUAL(constructorCounter, nObjects);
            } while (false);
            TESTS_ASSERT_EQUAL(lastAction, DESTRUCTOR);
            TESTS_ASSERT_EQUAL(destructorCounter, nObjects);
            reset_testarray();
        }
        test_reset_testarray();
    };

    // Default constructor test
    void test_assignment()
    {
        test_reset_testarray();
            for (unsigned int i = 0; i < 100; i++)
            {
                lastPutValue = cOSRand::rand();
                cArray<TESTARRAY> list(10);
                for (unsigned int j = 0; j < 10; j++)
                {
                    TESTS_ASSERT_EQUAL(list[j].m_global, lastPutValue);
                }
            }
        reset_testarray();
    };

    // Test the memory of the array
    void test_array_members()
    {
        for (unsigned int i = 0; i < 100; i++)
        {
            uint32 temp[256];
            uint32 len = cOSRand::rand() % 256;

            cArray<uint32> array(len);
            unsigned int j;
            // put value
            for (j = 0; j < len; j++)
            {
                temp[j] = cOSRand::rand();
                array[j] = temp[j];
            }

            // test value
            for (j = 0; j < len; j++)
            {
                TESTS_ASSERT_EQUAL(array[j], temp[j]);
            }

            // Test exception at wrong position.
            TESTS_EXCEPTION(array[len] = 10);
            TESTS_EXCEPTION(j = array[len]);
        }
    }

    // Test the page-round function
    void test_page_round()
    {
        cArray<uint32> array(10, 300);
        array[0] = 23;
        TESTS_EXCEPTION(array.changeSize(MAX_UINT, false));
        TESTS_ASSERT_EQUAL(array.getSize(), 10);
        TESTS_ASSERT_EQUAL(array[0], 23);
        TESTS_ASSERT_EQUAL(array.pageRound(0),     0);
        TESTS_ASSERT_EQUAL(array.pageRound(1),   300);
        TESTS_ASSERT_EQUAL(array.pageRound(10),  300);
        TESTS_ASSERT_EQUAL(array.pageRound(299), 300);
        TESTS_ASSERT_EQUAL(array.pageRound(300), 300);
        TESTS_ASSERT_EQUAL(array.pageRound(301), 600);
        TESTS_ASSERT_EQUAL(array.pageRound(310), 600);
        TESTS_ASSERT_EQUAL(array.pageRound(399), 600);
        for (unsigned int i = 0; i < 100; i++)
        {
            unsigned int newPageSize = (cOSRand::rand() % 1024) + 1;
            array.setPageSize(newPageSize);
            unsigned int j;
            TESTS_ASSERT_EQUAL(array.pageRound(0), 0);
            for (j = 1; j < newPageSize; j++)
            {
                TESTS_ASSERT_EQUAL(array.pageRound(j), newPageSize);
            }
            TESTS_ASSERT_EQUAL(array.pageRound(newPageSize), newPageSize);
            TESTS_ASSERT_EQUAL(array.pageRound(newPageSize+1), newPageSize*2);
        }
    }

    /*
     * Change the page size of an array which is already allocated and grow it
     * by less than a page. The allocated buffer isn't a multiple of the new
     * page size, so the array must still be reallocated (it used to only
     * change its size and write past the end of the buffer).
     */
    void test_grow_after_page_size_change()
    {
        cArray<uint> a(1);
        a[0] = 7;
        a.setPageSize(100);
        a.changeSize(0);
        for (uint i = 0; i < 150; i++)
        {
            a.changeSize(i + 1);
            a[i] = i * 3;
        }
        TESTS_ASSERT_EQUAL(a.getSize(), 150u);
        for (uint i = 0; i < 150; i++)
        {
            TESTS_ASSERT_EQUAL(a[i], i * 3);
        }
    }

    void test_swap()
    {
        uint i;
        cArray<uint32> array1(10);
        cArray<uint32> array2(4);
        for (uint x = 0; x < 100; x++)
        {
            TESTS_ASSERT_EQUAL(array1.getSize(), 10);
            TESTS_ASSERT_EQUAL(array2.getSize(), 4);
            for (i = 0; i < 10; i++)
                array1[i] = (x + i) * 2;
            for (i = 0; i < 4; i++)
                array2[i] = (x + i) * 4;

            array1.swap(array2);

            TESTS_ASSERT_EQUAL(array1.getSize(), 4);
            TESTS_ASSERT_EQUAL(array2.getSize(), 10);

            for (i = 0; i < 10; i++)
                TESTS_ASSERT_EQUAL(array2[i], (x + i) * 2);
            for (i = 0; i < 4; i++)
                TESTS_ASSERT_EQUAL(array1[i], (x + i) * 4);

            // Test for pointer collisions...
            for (i = 0; i < 4; i++)
                array1[i] = (x + i) * 6;
            for (i = 0; i < 10; i++)
                array2[i] = (x + i) * 7;

            for (i = 0; i < 4; i++)
                TESTS_ASSERT_EQUAL(array1[i], (x + i) * 6);
            for (i = 0; i < 10; i++)
                TESTS_ASSERT_EQUAL(array2[i], (x + i) * 7);

            array2.swap(array1);
        }
    }

    // Element type which counts its copies and moves
    class cCounted
    {
    public:
        cCounted() : m_v(0) {}
        cCounted(int v) : m_v(v) {}
        cCounted(const cCounted& o) : m_v(o.m_v) { s_copies++; }
        cCounted& operator = (const cCounted& o) { m_v = o.m_v; s_copies++; return *this; }
#ifdef XSTL_HAS_CXX11
        cCounted(cCounted&& o) : m_v(o.m_v) { s_moves++; }
        cCounted& operator = (cCounted&& o) { m_v = o.m_v; s_moves++; return *this; }
#endif
        int m_v;
        static unsigned s_copies;
        static unsigned s_moves;
    };

    void test_new_members()
    {
        cArray<int> a;
        TESTS_ASSERT_EQUAL(a.isEmpty(), true);
        TESTS_EXCEPTION(a.getFirst());
        TESTS_EXCEPTION(a.getLast());
        TESTS_EXCEPTION(a.removeLast());
        TESTS_EXCEPTION(a.remove(0));
        TESTS_EXCEPTION(a.insert(1, 5));
        for (int i = 0; i < 10; i++)
        {
            a.append(i);
        }
        TESTS_ASSERT_EQUAL(a.isEmpty(), false);
        TESTS_ASSERT_EQUAL(a.getFirst(), 0);
        TESTS_ASSERT_EQUAL(a.getLast(), 9);
        const cArray<int>& ca = a;
        TESTS_ASSERT_EQUAL(ca.getFirst(), 0);
        TESTS_ASSERT_EQUAL(ca.getLast(), 9);
        a.getLast() = 90;
        a.removeLast();
        TESTS_ASSERT_EQUAL(a.getSize(), 9);
        TESTS_ASSERT_EQUAL(a.getLast(), 8);

        // insert single, at front, middle, end
        a.insert(0, 100);
        a.insert(5, 500);
        a.insert(a.getSize(), 900);
        TESTS_ASSERT_EQUAL(a.getSize(), 12);
        TESTS_ASSERT_EQUAL(a[0], 100);
        TESTS_ASSERT_EQUAL(a[1], 0);
        TESTS_ASSERT_EQUAL(a[5], 500);
        TESTS_ASSERT_EQUAL(a[6], 4);
        TESTS_ASSERT_EQUAL(a[11], 900);
        TESTS_EXCEPTION(a.insert(13, 1));

        // insert a range
        int r[3] = { 7, 8, 9 };
        a.insert(2, r, 3);
        TESTS_ASSERT_EQUAL(a.getSize(), 15);
        TESTS_ASSERT_EQUAL(a[1], 0);
        TESTS_ASSERT_EQUAL(a[2], 7);
        TESTS_ASSERT_EQUAL(a[4], 9);
        TESTS_ASSERT_EQUAL(a[5], 1);
        a.insert(3, r, 0);
        TESTS_ASSERT_EQUAL(a.getSize(), 15);

        // remove
        a.remove(2, 3);
        TESTS_ASSERT_EQUAL(a.getSize(), 12);
        TESTS_ASSERT_EQUAL(a[2], 1);
        a.remove(0);
        TESTS_ASSERT_EQUAL(a[0], 0);
        a.remove(a.getSize() - 1);
        TESTS_ASSERT_EQUAL(a.getLast(), 8);
        TESTS_EXCEPTION(a.remove(a.getSize(), 1));
        TESTS_EXCEPTION(a.remove(2, a.getSize()));
        uint sz = a.getSize();
        a.remove(sz, 0);
        TESTS_ASSERT_EQUAL(a.getSize(), sz);
        a.remove(0, sz);
        TESTS_ASSERT_EQUAL(a.isEmpty(), true);
    }

    // insert where the source points into the array (forcing reallocation)
    void test_insert_aliasing()
    {
        cArray<int> a;
        for (int i = 0; i < 8; i++)
        {
            a.append(i);
        }
        a.reserve(a.getSize());
        TESTS_ASSERT_EQUAL(a.getCapacity(), a.getSize());
        a.insert(3, a.getBuffer() + 1, 4);
        TESTS_ASSERT_EQUAL(a.getSize(), 12);
        int expect[12] = { 0, 1, 2, 1, 2, 3, 4, 3, 4, 5, 6, 7 };
        for (uint i = 0; i < 12; i++)
        {
            TESTS_ASSERT_EQUAL(a[i], expect[i]);
        }
        // Appending an element of itself, when full
        a.reserve(a.getSize());
        a.changeSize(a.getSize());
        cArray<int> b(a.getBuffer(), a.getSize());
        b.reserve(b.getSize());
        b.append(b[2]);
        TESTS_ASSERT_EQUAL(b.getLast(), 2);
        // Self append
        b += b;
        TESTS_ASSERT_EQUAL(b.getSize(), 26);
        TESTS_ASSERT_EQUAL(b[13], 0);
        TESTS_ASSERT_EQUAL(b[25], 2);
    }

    void test_reserve_fill()
    {
        cArray<int> a;
        a.reserve(100);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 100);
        TESTS_ASSERT_EQUAL(a.getSize(), 0);
        int* buf = a.getBuffer();
        for (int i = 0; i < 100; i++)
        {
            a.append(i);
        }
        TESTS_ASSERT_EQUAL(a.getBuffer() == buf, true);
        a.reserve(10);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 100);

        cArray<int> f;
        f.changeSize(3, 7);
        TESTS_ASSERT_EQUAL(f.getSize(), 3);
        TESTS_ASSERT_EQUAL(f[0], 7);
        TESTS_ASSERT_EQUAL(f[2], 7);
        f.changeSize(5, 9);
        TESTS_ASSERT_EQUAL(f[2], 7);
        TESTS_ASSERT_EQUAL(f[3], 9);
        TESTS_ASSERT_EQUAL(f[4], 9);
        f.changeSize(2, 1);
        TESTS_ASSERT_EQUAL(f.getSize(), 2);
        // Fill from an element of the array itself
        f.changeSize(4000, f[1]);
        TESTS_ASSERT_EQUAL(f[3999], 7);
    }

    // 10^6 appends, count the reallocations
    void test_amortized_growth()
    {
        cArray<uint32> a;
        uint reallocs = 0;
        uint32* last = a.getBuffer();
        for (uint32 i = 0; i < 1000000; i++)
        {
            a.append(i);
            if (a.getBuffer() != last)
            {
                reallocs++;
                last = a.getBuffer();
                // A constant growth factor must fail here, not time out
                TESTS_ASSERT_EQUAL(reallocs <= 22, true);
            }
        }
        TESTS_ASSERT_EQUAL(a.getSize(), 1000000);
        TESTS_ASSERT_EQUAL(reallocs <= 22, true);
        for (uint32 i = 0; i < 1000000; i += 997)
        {
            TESTS_ASSERT_EQUAL(a[i], i);
        }

        // The same for cSArray
        cSArray<uint32> s;
        reallocs = 0;
        last = s.getBuffer();
        for (uint32 i = 0; i < 1000000; i++)
        {
            s.append(i);
            if (s.getBuffer() != last)
            {
                reallocs++;
                last = s.getBuffer();
                TESTS_ASSERT_EQUAL(reallocs <= 22, true);
            }
        }
        TESTS_ASSERT_EQUAL(s.getSize(), 1000000);
        TESTS_ASSERT_EQUAL(reallocs <= 22, true);
        TESTS_ASSERT_EQUAL(s[999999], 999999);

        // Page size: capacity is a multiple of the page
        cArray<uint32> p(uint(0), 300);
        p.append(1);
        TESTS_ASSERT_EQUAL(p.getCapacity(), 300);
        TESTS_ASSERT_EQUAL(p.getPageSize(), 300);
    }

    // Explicit changeSize keeps the exact pageRound allocation rules
    void test_change_size_exact()
    {
        cArray<uint32> a(uint(0), 100);
        a.changeSize(1);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 100);
        a.changeSize(101);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 200);
        a.changeSize(1000);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 1000);
        a.changeSize(500);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 500);
        a.changeSize(450);                       // less than a page: kept
        TESTS_ASSERT_EQUAL(a.getCapacity(), 500);
        a.changeSize(10, false);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 100);
        // After amortized growth an explicit shrink re-allocates exactly
        cArray<uint32> b(uint(0), 100);
        for (uint i = 0; i < 1000; i++)
        {
            b.append(i);
        }
        b.changeSize(150);
        TESTS_ASSERT_EQUAL(b.getCapacity(), 200);
        cArray<uint32> c(7);
        TESTS_ASSERT_EQUAL(c.getCapacity(), 7);
        cSArray<uint32> d(uint(0), 64);
        d.changeSize(65);
        TESTS_ASSERT_EQUAL(d.getCapacity(), 128);
    }

    // Element type which counts its default constructions
    class cBorn
    {
    public:
        cBorn() : m_v(-1) { s_born++; }
        int m_v;
        static unsigned s_born;
    };

    void test_change_size_capacity()
    {
        // Growing one by one is geometric: bounded reallocations
        cArray<uint32> a;
        uint reallocs = 0;
        uint32* last = a.getBuffer();
        for (uint32 i = 0; i < 1000000; i++)
        {
            a.changeSize(i + 1);
            a[i] = i;
            if (a.getBuffer() != last)
            {
                reallocs++;
                last = a.getBuffer();
            }
        }
        TESTS_ASSERT_EQUAL(reallocs <= 22, true);
        TESTS_ASSERT_EQUAL(a.getSize(), 1000000);
        for (uint32 i = 0; i < 1000000; i += 991)
        {
            TESTS_ASSERT_EQUAL(a[i], i);
        }

        // Shrinking and growing within the capacity never reallocates
        uint32* buf = a.getBuffer();
        uint cap = a.getCapacity();
        a.changeSize(10);
        TESTS_ASSERT_EQUAL(a.getBuffer() == buf, true);
        TESTS_ASSERT_EQUAL(a.getCapacity(), cap);
        for (uint i = 0; i < 100; i++)
        {
            a.changeSize(i + 1);
            a.changeSize(cap - i);
            TESTS_ASSERT_EQUAL(a.getBuffer() == buf, true);
        }
        TESTS_ASSERT_EQUAL(a[0], 0);
        a.changeSize(0);
        TESTS_ASSERT_EQUAL(a.getBuffer() == buf, true);

        // The same for cSArray
        cSArray<uint32> s;
        reallocs = 0;
        last = s.getBuffer();
        for (uint32 i = 0; i < 100000; i++)
        {
            s.changeSize(i + 1);
            s[i] = i;
            if (s.getBuffer() != last)
            {
                reallocs++;
                last = s.getBuffer();
            }
        }
        TESTS_ASSERT_EQUAL(reallocs <= 18, true);
        buf = s.getBuffer();
        s.changeSize(3);
        s.changeSize(60000);
        TESTS_ASSERT_EQUAL(s.getBuffer() == buf, true);
        TESTS_ASSERT_EQUAL(s[2], 2);

        // Within the capacity no buffer is built: only the six dropped and the six regrown
        // elements are reset, each from a temporary T()
        cArray<cBorn> b;
        b.changeSize(8);
        unsigned born = cBorn::s_born;
        b.changeSize(2);
        b.changeSize(8);
        TESTS_ASSERT_EQUAL(cBorn::s_born, born + 12);
    }

    void test_change_size_regrow_values()
    {
        // Elements past the size are fresh (T()) after a regrow
        cArray<cCounted> c;
        c.changeSize(10);
        for (uint i = 0; i < 10; i++) c[i].m_v = 100 + i;
        c.changeSize(5);
        c.changeSize(10);
        for (uint i = 0; i < 5; i++) TESTS_ASSERT_EQUAL(c[i].m_v, 100 + (int)i);
        for (uint i = 5; i < 10; i++) TESTS_ASSERT_EQUAL(c[i].m_v, 0);

        // The same through changeSize(0) (fast path keeps the buffer)
        c.changeSize(0);
        c.changeSize(4);
        for (uint i = 0; i < 4; i++) TESTS_ASSERT_EQUAL(c[i].m_v, 0);

        // Values written past a smaller size and the fill overload
        cArray<int> a;
        a.changeSize(10);
        for (uint i = 0; i < 10; i++) a[i] = 7;
        a.changeSize(5);
        a.changeSize(10, 42);
        for (uint i = 0; i < 5; i++) TESTS_ASSERT_EQUAL(a[i], 7);
        for (uint i = 5; i < 10; i++) TESTS_ASSERT_EQUAL(a[i], 42);

        // A shrink releases what the tail held
        cSmartPtr<int> held(new int(5));
        cArray<cSmartPtr<int> > l;
        l.changeSize(6);
        for (uint i = 0; i < 6; i++) l[i] = held;
        TESTS_ASSERT_EQUAL(held.getCounter().getValue(), 7);
        l.changeSize(2);
        TESTS_ASSERT_EQUAL(held.getCounter().getValue(), 3);
        l.changeSize(6);
        TESTS_ASSERT_EQUAL(held.getCounter().getValue(), 3);
        TESTS_ASSERT_EQUAL(l[5].isEmpty(), true);

        // cSArray: the tail is zero after shrink and regrow
        cSArray<uint32> s;
        s.changeSize(10);
        for (uint i = 0; i < 10; i++) s[i] = 0xdeadbeef;
        s.changeSize(4);
        s.changeSize(10);
        for (uint i = 0; i < 4; i++) TESTS_ASSERT_EQUAL(s[i], 0xdeadbeef);
        for (uint i = 4; i < 10; i++) TESTS_ASSERT_EQUAL(s[i], 0);
    }

    void test_change_size_explicit_page()
    {
        cArray<uint32> a(uint(0), 100);
        a.changeSize(10);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 100);
        uint32* buf = a.getBuffer();
        a.changeSize(100);
        a.changeSize(1);
        TESTS_ASSERT_EQUAL(a.getBuffer() == buf, true);
        a.changeSize(101);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 200);
        a.changeSize(1000);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 1000);
        a.changeSize(950);                       // less than a page: kept
        TESTS_ASSERT_EQUAL(a.getCapacity(), 1000);
        a.changeSize(500);                       // a page or more: shrinks
        TESTS_ASSERT_EQUAL(a.getCapacity(), 500);
        a.setPageSize(0);
        a.changeSize(100);                       // no page: never shrinks
        TESTS_ASSERT_EQUAL(a.getCapacity(), 500);

        cSArray<uint32> s(uint(0), 64);
        s.changeSize(10);
        TESTS_ASSERT_EQUAL(s.getCapacity(), 64);
        s.changeSize(200);
        TESTS_ASSERT_EQUAL(s.getCapacity(), 256);
        s.changeSize(10);
        TESTS_ASSERT_EQUAL(s.getCapacity(), 64);
    }

    void test_change_size_free()
    {
        cArray<uint32> a;
        a.changeSize(100);
        a.changeSize(0);                          // kept
        TESTS_ASSERT_EQUAL(a.getBuffer() != NULL, true);
        TESTS_ASSERT_EQUAL(a.getCapacity() >= 100, true);
        a.changeSize(100);
        a.changeSize(0, false);                   // freed
        TESTS_ASSERT_EQUAL(a.getSize(), 0);
        TESTS_ASSERT_EQUAL(a.getCapacity(), 0);
        TESTS_ASSERT_EQUAL(a.getBuffer() == NULL, true);
        a.changeSize(10);
        a.changeSize(10, false);                  // reallocated, exact size
        TESTS_ASSERT_EQUAL(a.getCapacity(), 10);
        cSArray<uint32> s;
        s.changeSize(100);
        s.changeSize(0, false);
        TESTS_ASSERT_EQUAL(s.getCapacity(), 0);
        TESTS_ASSERT_EQUAL(s.getBuffer() == NULL, true);
    }

    void test_move()
    {
        cArray<cCounted> a;
        for (int i = 0; i < 5; i++)
        {
            a.append(cCounted(i));
        }
        cCounted::s_copies = 0;
        cCounted::s_moves = 0;
        cArray<cCounted> b(a);                    // a copy
        TESTS_ASSERT_EQUAL(cCounted::s_copies, 5);
        cCounted::s_copies = 0;
#ifdef XSTL_HAS_CXX11
        cCounted* buf = a.getBuffer();
        cArray<cCounted> c(t_move(a));
        TESTS_ASSERT_EQUAL(c.getBuffer() == buf, true);
        TESTS_ASSERT_EQUAL(a.getSize(), 0);
        TESTS_ASSERT_EQUAL(a.getBuffer() == NULL, true);
        TESTS_ASSERT_EQUAL(c.getSize(), 5);
        TESTS_ASSERT_EQUAL(c[4].m_v, 4);
        b = t_move(c);
        TESTS_ASSERT_EQUAL(b.getBuffer() == buf, true);
        TESTS_ASSERT_EQUAL(c.getSize(), 0);
        TESTS_ASSERT_EQUAL(cCounted::s_copies, 0);
        TESTS_ASSERT_EQUAL(cCounted::s_moves, 0);

        // Growing relocates by moving
        cArray<cCounted> d;
        cCounted::s_copies = 0;
        for (int i = 0; i < 1000; i++)
        {
            d.append(cCounted(i));
        }
        TESTS_ASSERT_EQUAL(cCounted::s_copies, 0);
        TESTS_ASSERT_EQUAL(d[999].m_v, 999);

        // remove() and insert() shift by moving
        cArray<cCounted> m;
        for (int i = 0; i < 20; i++)
        {
            m.append(cCounted(i));
        }
        cCounted::s_copies = 0;
        cCounted::s_moves = 0;
        m.remove(2, 3);
        TESTS_ASSERT_EQUAL(cCounted::s_copies, 0);
        TESTS_ASSERT_EQUAL(cCounted::s_moves, 15);
        TESTS_ASSERT_EQUAL(m.getSize(), 17);
        TESTS_ASSERT_EQUAL(m[2].m_v, 5);
        cCounted v(99);
        m.reserve(40);
        cCounted::s_copies = 0;
        cCounted::s_moves = 0;
        m.insert(0, v);
        TESTS_ASSERT_EQUAL(cCounted::s_moves, 17);
        TESTS_ASSERT_EQUAL(m[0].m_v, 99);

        // Arrays of arrays: no element copies
        cArray< cArray<cCounted> > outer;
        for (int i = 0; i < 100; i++)
        {
            cArray<cCounted> inner;
            for (int j = 0; j < 10; j++)
            {
                inner.append(cCounted(j + i));
            }
            outer.append(t_move(inner));
        }
        cCounted::s_copies = 0;
        for (int i = 0; i < 1000; i++)
        {
            outer.append(cArray<cCounted>(1));
        }
        cArray< cArray<cCounted> > moved(t_move(outer));
        TESTS_ASSERT_EQUAL(cCounted::s_copies, 0);
        TESTS_ASSERT_EQUAL(moved.getSize(), 1100);
        TESTS_ASSERT_EQUAL(moved[99][9].m_v, 108);
        TESTS_ASSERT_EQUAL(outer.getSize(), 0);

        // cSArray
        cSArray<uint32> s(3);
        s[0] = 1; s[1] = 2; s[2] = 3;
        uint32* sbuf = s.getBuffer();
        cSArray<uint32> s2(t_move(s));
        TESTS_ASSERT_EQUAL(s2.getBuffer() == sbuf, true);
        TESTS_ASSERT_EQUAL(s.getSize(), 0);
        cSArray<uint32> s3;
        s3 = t_move(s2);
        TESTS_ASSERT_EQUAL(s3.getBuffer() == sbuf, true);
        TESTS_ASSERT_EQUAL(s3[2], 3);
        s3.append(uint32(4));
        TESTS_ASSERT_EQUAL(s3[3], 4);
#endif
    }

    // cSArray: an allocation that is not a multiple of a small page
    void test_sarray_small_page()
    {
        cSArray<unsigned> a(uint(0), 3);
        a.append(1u);
        TESTS_ASSERT_EQUAL(a.getCapacity() >= 4, true);
        a.changeSize(5);
        TESTS_ASSERT_EQUAL(a.getCapacity() >= 5, true);
        for (uint i = 0; i < 5; i++) a[i] = i;
        TESTS_ASSERT_EQUAL(a[4], 4);

        cSArray<unsigned> b(uint(0), 16);
        b.reserve(5);
        b.changeSize(6);
        TESTS_ASSERT_EQUAL(b.getCapacity() >= 6, true);
        for (uint i = 0; i < 6; i++) b[i] = i;
        TESTS_ASSERT_EQUAL(b[5], 5);

        cArray<unsigned> c(uint(0), 3);
        c.append(1u);
        c.changeSize(5);
        for (uint i = 0; i < 5; i++) c[i] = i;
        cArray<unsigned> d(uint(0), 16);
        d.reserve(5);
        d.changeSize(6);
        for (uint i = 0; i < 6; i++) d[i] = i;
        TESTS_ASSERT_EQUAL(d[5], 5);
    }

    // cSArray: serialization round trip, ==, < and the new members
    void test_sarray()
    {
        cSArray<uint16> a;
        for (uint16 i = 0; i < 100; i++)
        {
            a.append(i * 3);
        }
        cSArray<uint16> b(a);
        TESTS_ASSERT_EQUAL(a == b, true);
        b.append(1);
        TESTS_ASSERT_EQUAL(a == b, false);
        TESTS_ASSERT_EQUAL(a < b, true);
        b.removeLast();
        TESTS_ASSERT_EQUAL(a == b, true);
        b.insert(1, 777);
        TESTS_ASSERT_EQUAL(b[1], 777);
        TESTS_ASSERT_EQUAL(b[2], 3);
        b.remove(1);
        TESTS_ASSERT_EQUAL(a == b, true);
        b.changeSize(102, uint16(5));
        TESTS_ASSERT_EQUAL(b[101], 5);
        b += a;
        TESTS_ASSERT_EQUAL(b.getSize(), 202);
        TESTS_ASSERT_EQUAL(b[201], 99 * 3);
        b += b;
        TESTS_ASSERT_EQUAL(b.getSize(), 404);
        TESTS_ASSERT_EQUAL(b[403], 99 * 3);

        // Serialize / deserialize round trip (built by append)
        cSArray<uint32> big;
        for (uint i = 0; i < 70000; i++) big.append(i * 7);
        cMemoryStream stream;
        big.serialize(stream);
        TESTS_ASSERT_EQUAL(stream.length(), 4 + 70000 * 4);
        stream.seek(0, basicInput::IO_SEEK_SET);
        cSArray<uint32> back;
        back.deserialize(stream);
        TESTS_ASSERT_EQUAL(back.getSize(), 70000);
        TESTS_ASSERT_EQUAL(back == big, true);
    }

    // Perform the test
    virtual void test()
    {
        // Init random generator.
        for (uint i = 0; i < 100; i++) cOSRand::rand();

        // Start the tests.
        test_constructors_array();
        test_assignment();
        test_array_members();
        test_page_round();
        test_grow_after_page_size_change();
        test_swap();
        test_new_members();
        test_insert_aliasing();
        test_reserve_fill();
        test_amortized_growth();
        test_change_size_exact();
        test_change_size_capacity();
        test_change_size_regrow_values();
        test_change_size_explicit_page();
        test_change_size_free();
        test_move();
        test_sarray();
        test_sarray_small_page();
    };

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};


unsigned cTestArray::cCounted::s_copies = 0;
unsigned cTestArray::cCounted::s_moves = 0;
unsigned cTestArray::cBorn::s_born = 0;

// Instance test object
cTestArray g_globalTestArray;

