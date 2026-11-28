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
 * test_uniquePtr.cpp
 *
 * cUniquePtr: transfer, derived-to-base moves, reset, destruction counts and
 * storage in cArray.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/array.h"
#include "xStl/data/string.h"
#include "xStl/data/uniquePtr.h"
#include "tests.h"

#ifdef XSTL_HAS_CXX11

namespace {

int g_alive = 0;
int g_destroyed = 0;

struct Base
{
    explicit Base(int v = 0) : value(v) { g_alive++; }
    virtual ~Base() { g_alive--; g_destroyed++; }
    virtual int id() const { return 1; }
    int value;
};

struct Derived : public Base
{
    explicit Derived(int v = 0) : Base(v) {}
    virtual int id() const { return 2; }
};

} // namespace

class cTestUniquePtr : public cTestObject
{
public:
    virtual void test()
    {
        g_alive = g_destroyed = 0;
        {
            cUniquePtr<Base> empty;
            TESTS_ASSERT(empty.isEmpty());
            TESTS_ASSERT(empty.getPointer() == NULL);
            TESTS_ASSERT(empty == cUniquePtr<Base>());
        }
        TESTS_ASSERT_EQUAL(g_destroyed, 0);

        // Ownership, access and transfer.
        {
            cUniquePtr<Base> a(new Base(7));
            TESTS_ASSERT(!a.isEmpty());
            TESTS_ASSERT_EQUAL(a->value, 7);
            TESTS_ASSERT_EQUAL((*a).value, 7);
            Base* raw = a.getPointer();
            cUniquePtr<Base> b(t_move(a));
            TESTS_ASSERT(a.isEmpty());
            TESTS_ASSERT(b.getPointer() == raw);
            TESTS_ASSERT(a != b);
            TESTS_ASSERT_EQUAL(g_alive, 1);

            cUniquePtr<Base> c;
            c = t_move(b);
            TESTS_ASSERT(b.isEmpty());
            TESTS_ASSERT(c.getPointer() == raw);

            // Assigning over a full pointer deletes the old object.
            cUniquePtr<Base> d(new Base(9));
            TESTS_ASSERT_EQUAL(g_alive, 2);
            d = t_move(c);
            TESTS_ASSERT_EQUAL(g_alive, 1);
            TESTS_ASSERT_EQUAL(d->value, 7);

            cUniquePtr<Base> e(new Base(3));
            d.swap(e);
            TESTS_ASSERT_EQUAL(d->value, 3);
            TESTS_ASSERT_EQUAL(e->value, 7);
        }
        TESTS_ASSERT_EQUAL(g_alive, 0);
        TESTS_ASSERT_EQUAL(g_destroyed, 3);

        // Derived to base, construction and assignment.
        g_destroyed = 0;
        {
            cUniquePtr<Derived> d(new Derived(5));
            cUniquePtr<Base> b(t_move(d));
            TESTS_ASSERT(d.isEmpty());
            TESTS_ASSERT_EQUAL(b->id(), 2);
            TESTS_ASSERT_EQUAL(b->value, 5);

            cUniquePtr<Base> b2(new Base(1));
            b2 = cUniquePtr<Derived>(new Derived(6));
            TESTS_ASSERT_EQUAL(g_destroyed, 1);
            TESTS_ASSERT_EQUAL(b2->id(), 2);
            TESTS_ASSERT_EQUAL(g_alive, 2);
        }
        TESTS_ASSERT_EQUAL(g_alive, 0);
        TESTS_ASSERT_EQUAL(g_destroyed, 3);

        // release and reset.
        g_destroyed = 0;
        {
            cUniquePtr<Base> a(new Base(1));
            Base* raw = a.release();
            TESTS_ASSERT(a.isEmpty());
            TESTS_ASSERT_EQUAL(g_destroyed, 0);
            a.reset(raw);
            TESTS_ASSERT(a.getPointer() == raw);

            // Same pointer: nothing is deleted.
            a.reset(a.getPointer());
            TESTS_ASSERT_EQUAL(g_destroyed, 0);
            TESTS_ASSERT_EQUAL(a->value, 1);

            a.reset(new Base(2));
            TESTS_ASSERT_EQUAL(g_destroyed, 1);
            TESTS_ASSERT_EQUAL(a->value, 2);
            a.reset();
            TESTS_ASSERT(a.isEmpty());
            TESTS_ASSERT_EQUAL(g_destroyed, 2);
            a.reset();
            TESTS_ASSERT_EQUAL(g_destroyed, 2);
        }
        TESTS_ASSERT_EQUAL(g_alive, 0);

        // cArray: elements are moved on growth, never copied or double freed.
        g_destroyed = 0;
        {
            cArray< cUniquePtr<Base> > array;
            for (int i = 0; i < 1000; i++)
            {
                if (i & 1)
                    array.append(cUniquePtr<Base>(new Derived(i)));
                else
                    array.append(cUniquePtr<Base>(new Base(i)));
            }
            TESTS_ASSERT_EQUAL(g_alive, 1000);
            TESTS_ASSERT_EQUAL(g_destroyed, 0);
            for (int i = 0; i < 1000; i++)
            {
                TESTS_ASSERT_EQUAL(array[i]->value, i);
                TESTS_ASSERT_EQUAL(array[i]->id(), (i & 1) ? 2 : 1);
            }

            cArray< cUniquePtr<Base> > moved(t_move(array));
            TESTS_ASSERT_EQUAL(moved.getSize(), 1000);
            TESTS_ASSERT_EQUAL(g_alive, 1000);
            // removeLast() only shrinks the size: the spare slot keeps its
            // object until it is overwritten or the array is destroyed.
            moved.removeLast();
            TESTS_ASSERT_EQUAL(moved.getSize(), 999);
            TESTS_ASSERT_EQUAL(g_alive, 1000);
        }
        TESTS_ASSERT_EQUAL(g_alive, 0);
        TESTS_ASSERT_EQUAL(g_destroyed, 1000);

        // Self-move and self-swap keep the object.
        g_destroyed = 0;
        {
            cUniquePtr<Base> a(new Base(4));
            cUniquePtr<Base>& alias = a;
            Base* raw = a.getPointer();
            a = t_move(alias);
            TESTS_ASSERT(a.getPointer() == raw);
            a.swap(alias);
            TESTS_ASSERT(a.getPointer() == raw);
            TESTS_ASSERT_EQUAL(g_destroyed, 0);
        }
        TESTS_ASSERT_EQUAL(g_destroyed, 1);

        // An lvalue append of a move-only element throws at run time.
        {
            cArray< cUniquePtr<Base> > array;
            cUniquePtr<Base> lvalue(new Base(1));
            bool thrown = false;
            try { array.append(lvalue); }
            catch (cException& e) { thrown = (e.getID() == EXCEPTION_VIOLATION); }
            TESTS_ASSERT(thrown);
            TESTS_ASSERT(!lvalue.isEmpty());
        }

        // Self-append at full capacity (copyable T): the reference points
        // into the buffer that is reallocated.
        {
            cArray<cString> strings;
            strings.setPageSize(1); // every append starts at full capacity
            strings.append(cString(XSTL_STRING("alpha")));
            for (int i = 0; i < 64; i++)
            {
                strings.append(strings[0]);
            }
            TESTS_ASSERT_EQUAL(strings.getSize(), 65);
            for (uint i = 0; i < strings.getSize(); i++)
            {
                TESTS_ASSERT(strings[i] == cString(XSTL_STRING("alpha")));
            }
            cArray<cString> tight(1);
            tight[0] = XSTL_STRING("beta");
            tight.setPageSize(1);
            tight.append(tight[0]);
            TESTS_ASSERT_EQUAL(tight.getSize(), 2);
            TESTS_ASSERT(tight[1] == cString(XSTL_STRING("beta")));
        }

        // Members that copy elements are rejected at compile time for a
        // move-only element type. The line below fails to compile (use of
        // the deleted copy constructor, then an incomplete type
        // 'cArrayElementIsNotCopyAssignable<cUniquePtr<Base>>').
        // insert(), the pointer constructor and the virtual members compile
        // and throw EXCEPTION_VIOLATION at run time.
        //   cArray< cUniquePtr<Base> > bad;
        //   bad.changeSize(3, cUniquePtr<Base>());
    }

    virtual cString getName() { return __FILE__; }
};

cTestUniquePtr g_globalTestUniquePtr;

#endif // XSTL_HAS_CXX11
