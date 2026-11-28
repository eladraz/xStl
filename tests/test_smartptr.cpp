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
 * test_smartptr.cpp
 *
 * Test the cSmartPtr class.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include <stdlib.h>
#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/os/osrand.h"
#include "xStl/data/smartptr.h"
#include "xStl/data/list.h"
#include "xStl/os/threadedClass.h"
#include "xStl/data/array.h"
#include "xStl/utils/move.h"
#include "xStl/except/trace.h"
#include "../../xStl/tests/tests.h"


/*
 * Reference count object test
 */
class A
{
public:
    A()
    {
        //TRACE(TRACE_LOW, "New object constructed");
        m_member = cOSRand::rand();
    }
    ~A()
    {
        //TRACE(TRACE_LOW, "Object destruct");
    }

    int& getMember() { return m_member; }

private:
    int m_member;
};



/*
 * Count the heap allocations of the test program (GCC/Clang, no sanitizer), used to
 * prove that an empty smart-pointer allocates nothing.
 */
#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if (defined(__GNUC__) || defined(__clang__)) && \
    (!defined(__SANITIZE_ADDRESS__)) && (!defined(__SANITIZE_THREAD__)) && \
    (!__has_feature(address_sanitizer)) && (!__has_feature(thread_sanitizer))
// (the sanitizers bring their own operator new)
#define SMARTPTR_TEST_COUNT_NEW
static unsigned long g_newCalls = 0;
void* operator new(size_t size)
{
    __atomic_fetch_add(&g_newCalls, 1, __ATOMIC_RELAXED);
    void* p = malloc(size ? size : 1);
    if (p == NULL) XSTL_THROW(cException, XSTL_STRING("out of memory"));
    return p;
}
void* operator new[](size_t size)
{
    __atomic_fetch_add(&g_newCalls, 1, __ATOMIC_RELAXED);
    void* p = malloc(size ? size : 1);
    if (p == NULL) XSTL_THROW(cException, XSTL_STRING("out of memory"));
    return p;
}
#ifdef XSTL_HAS_CXX11
#define SMARTPTR_TEST_NOTHROW noexcept
#else
#define SMARTPTR_TEST_NOTHROW throw()
#endif
void operator delete(void* p) SMARTPTR_TEST_NOTHROW { free(p); }
void operator delete[](void* p) SMARTPTR_TEST_NOTHROW { free(p); }
#if (__cplusplus >= 201402L)
void operator delete(void* p, size_t) SMARTPTR_TEST_NOTHROW { free(p); }
void operator delete[](void* p, size_t) SMARTPTR_TEST_NOTHROW { free(p); }
#endif
static unsigned long newCalls()
{
    return __atomic_load_n(&g_newCalls, __ATOMIC_RELAXED);
}
#endif

/*
 * An object which counts its live instances
 */
class cLive
{
public:
    cLive(int v = 0) : m_v(v) { s_live++; }
    ~cLive() { s_live--; }
    int m_v;
    static int s_live;
private:
    cLive(const cLive&);
};
int cLive::s_live = 0;

#define STRESS_THREADS (4)
#define STRESS_ROUNDS  (20000)

/*
 * Thread which copies and destroys a shared smart-pointer
 */
class cSmartPtrStress : public cThreadedClass
{
public:
    cSmartPtrStress(const cSmartPtr<cLive>& shared) : m_shared(shared), m_sum(0) {}
    virtual void run()
    {
        for (int i = 0; i < STRESS_ROUNDS; i++)
        {
            cSmartPtr<cLive> a(m_shared);
            cSmartPtr<cLive> b;
            b = a;
            cSmartPtr<cLive> c(b);
            m_sum += c->m_v;
#ifdef XSTL_HAS_CXX11
            cSmartPtr<cLive> d(t_move(c));
            m_sum += d->m_v;
#endif
        }
    }
    // A private reference: threads share the object, not the smart-pointer
    cSmartPtr<cLive> m_shared;
    long m_sum;
};

/*
 * A linked list node: the smart-pointer 'next' lives inside the object which
 * the head smart-pointer owns.
 */
class cNode
{
public:
    cNode(int v) : m_v(v) { s_live++; }
    ~cNode() { s_live--; }
    int m_v;
    cSmartPtr<cNode> m_next;
    static int s_live;
};
int cNode::s_live = 0;

#if defined(__GNUC__) || defined(__clang__)
#define SMARTPTR_TEST_RELEASE
/*
 * Thread which holds its own reference and drops it when told to
 */
class cSmartPtrRelease : public cThreadedClass
{
public:
    cSmartPtrRelease(const cSmartPtr<cLive>& shared, int* go, int* done) :
        m_ptr(shared), m_go(go), m_done(done) {}
    virtual void run()
    {
        while (__atomic_load_n(m_go, __ATOMIC_ACQUIRE) == 0) {}
        m_ptr = cSmartPtr<cLive>();
        // Publish the release (the thread class joins without a visible fence)
        __atomic_add_fetch(m_done, 1, __ATOMIC_RELEASE);
    }
    cSmartPtr<cLive> m_ptr;
    int* m_go;
    int* m_done;
};
#endif

class cTestSmartPtr : public cTestObject
{
public:

    void test_empty()
    {
        cSmartPtr<A> e1;
        cSmartPtr<A> e2;
        cSmartPtr<A> e3((A*)NULL);
        TESTS_ASSERT_EQUAL(e1.isEmpty(), true);
        TESTS_ASSERT_EQUAL(e1.getPointer() == NULL, true);
        TESTS_ASSERT_EQUAL(e1 == e2, true);
        TESTS_ASSERT_EQUAL(e1 == e3, true);
        TESTS_ASSERT_EQUAL(e1 != e2, false);
        TESTS_EXCEPTION(e1.getCounter());
        TESTS_EXCEPTION(e3.getCounter());
        cSmartPtr<A> copy(e1);
        TESTS_ASSERT_EQUAL(copy.isEmpty(), true);
        TESTS_EXCEPTION(copy.getCounter());
        e2 = e1;
        TESTS_ASSERT_EQUAL(e2.isEmpty(), true);
        cSmartPtr<A>& e2ref = e2;
        e2 = e2ref;
        TESTS_ASSERT_EQUAL(e2.isEmpty(), true);

        cSmartPtr<A> full(new A());
        TESTS_ASSERT_EQUAL(full.isEmpty(), false);
        TESTS_ASSERT_EQUAL(e1 == full, false);
        TESTS_ASSERT_EQUAL(e1 != full, true);
        full = e1;                       // release by assigning an empty one
        TESTS_ASSERT_EQUAL(full.isEmpty(), true);
    }

    void test_no_allocation()
    {
#ifdef SMARTPTR_TEST_COUNT_NEW
        unsigned long before = newCalls();
        {
            cSmartPtr<A> e1;
            cSmartPtr<A> e2(e1);
            cSmartPtr<A> e3((A*)NULL);
            e1 = e3;
            e2 = e1;
#ifdef XSTL_HAS_CXX11
            cSmartPtr<A> e4(t_move(e1));
            e2 = t_move(e4);
#endif
        }
        TESTS_ASSERT_EQUAL(newCalls() - before, 0);

        // An adopted pointer allocates the object and one counter only
        A* raw = new A();
        before = newCalls();
        {
            cSmartPtr<A> p(raw);
            cSmartPtr<A> q(p);
            cSmartPtr<A> r;
            r = q;
        }
        TESTS_ASSERT_EQUAL(newCalls() - before, 1);
#endif
    }

    void test_refcount()
    {
        cLive::s_live = 0;
        {
            cSmartPtr<cLive> a(new cLive(7));
            TESTS_ASSERT_EQUAL(cLive::s_live, 1);
            TESTS_ASSERT_EQUAL(a.getCounter().getValue(), 1);
            {
                cSmartPtr<cLive> b(a);
                TESTS_ASSERT_EQUAL(a.getCounter().getValue(), 2);
                cSmartPtr<cLive> c;
                c = b;
                TESTS_ASSERT_EQUAL(a.getCounter().getValue(), 3);
                TESTS_ASSERT_EQUAL(a == c, true);
                c = a;                      // same object: still three
                TESTS_ASSERT_EQUAL(a.getCounter().getValue(), 3);
                c = cSmartPtr<cLive>();     // drop one
                TESTS_ASSERT_EQUAL(a.getCounter().getValue(), 2);
            }
            TESTS_ASSERT_EQUAL(a.getCounter().getValue(), 1);
            TESTS_ASSERT_EQUAL(cLive::s_live, 1);
            TESTS_ASSERT_EQUAL(a->m_v, 7);
        }
        TESTS_ASSERT_EQUAL(cLive::s_live, 0);

        // The destruction method is kept per smart-pointer
        cSmartPtr<cLive> none(new cLive(1), SMARTPTR_DESTRUCT_NONE);
        TESTS_ASSERT_EQUAL(none.getDestructMethod() == SMARTPTR_DESTRUCT_NONE, true);
        cLive* leaked = none.getPointer();
        none = cSmartPtr<cLive>();
        TESTS_ASSERT_EQUAL(cLive::s_live, 1);
        delete leaked;
        TESTS_ASSERT_EQUAL(cLive::s_live, 0);
    }

    void test_assign_pointer()
    {
        cSmartPtr<cLive> p(new cLive(1));
        cLive* other = new cLive(2);
        cSmartPtr<cLive>& ret = (p = other);
        TESTS_ASSERT_EQUAL(&ret == &p, true);
        TESTS_ASSERT_EQUAL(p->m_v, 2);
        TESTS_ASSERT_EQUAL(cLive::s_live, 1);
        TESTS_ASSERT_EQUAL(p.getCounter().getValue(), 1);
        cSmartPtr<cLive>& ret2 = (p = (cLive*)NULL);
        TESTS_ASSERT_EQUAL(&ret2 == &p, true);
        TESTS_ASSERT_EQUAL(p.isEmpty(), true);
        TESTS_ASSERT_EQUAL(cLive::s_live, 0);
        TESTS_EXCEPTION(p.getCounter());
    }

    void test_move()
    {
#ifdef XSTL_HAS_CXX11
        cLive::s_live = 0;
        cSmartPtr<cLive> a(new cLive(5));
        cLive* raw = a.getPointer();
        cSmartPtr<cLive> shared(a);
        TESTS_ASSERT_EQUAL(shared.getCounter().getValue(), 2);

        // move constructor: no count change, source empty and valid
        cSmartPtr<cLive> b(t_move(a));
        TESTS_ASSERT_EQUAL(b.getPointer() == raw, true);
        TESTS_ASSERT_EQUAL(a.isEmpty(), true);
        TESTS_ASSERT_EQUAL(a.getPointer() == NULL, true);
        TESTS_EXCEPTION(a.getCounter());
        TESTS_ASSERT_EQUAL(b.getCounter().getValue(), 2);

        // the moved-from object can be reused
        a = b;
        TESTS_ASSERT_EQUAL(b.getCounter().getValue(), 3);
        cSmartPtr<cLive> c;
        c = t_move(a);
        TESTS_ASSERT_EQUAL(a.isEmpty(), true);
        TESTS_ASSERT_EQUAL(c.getPointer() == raw, true);
        TESTS_ASSERT_EQUAL(c.getCounter().getValue(), 3);

        // move assignment releases the old reference
        cSmartPtr<cLive> d(new cLive(9));
        TESTS_ASSERT_EQUAL(cLive::s_live, 2);
        d = t_move(c);
        TESTS_ASSERT_EQUAL(cLive::s_live, 1);
        TESTS_ASSERT_EQUAL(d.getCounter().getValue(), 3);
        TESTS_ASSERT_EQUAL(c.isEmpty(), true);

        // moving an empty pointer
        cSmartPtr<cLive> e(t_move(c));
        TESTS_ASSERT_EQUAL(e.isEmpty(), true);
        e = t_move(a);
        TESTS_ASSERT_EQUAL(e.isEmpty(), true);

        // self move keeps the object (through a reference to defeat -Wself-move)
        cSmartPtr<cLive>& dref = d;
        d = t_move(dref);
        TESTS_ASSERT_EQUAL(d.getPointer() == raw, true);
        TESTS_ASSERT_EQUAL(d.getCounter().getValue(), 3);
        TESTS_ASSERT_EQUAL(d->m_v, 5);

        // the destruction method moves along
        cSmartPtr<cLive> n(new cLive(3), SMARTPTR_DESTRUCT_NONE);
        cLive* nraw = n.getPointer();
        cSmartPtr<cLive> n2(t_move(n));
        TESTS_ASSERT_EQUAL(n2.getDestructMethod() == SMARTPTR_DESTRUCT_NONE, true);
        TESTS_ASSERT_EQUAL(n.getDestructMethod() == SMARTPTR_DESTRUCT_DELETE, true);
        n2 = cSmartPtr<cLive>();
        delete nraw;

        d = cSmartPtr<cLive>();
        b = cSmartPtr<cLive>();
        shared = cSmartPtr<cLive>();
        TESTS_ASSERT_EQUAL(cLive::s_live, 0);

        // A move is cheaper than a copy: the count does not change
        {
            cArray<cSmartPtr<cLive> > arr;
            for (int i = 0; i < 100; i++)
            {
                arr.append(cSmartPtr<cLive>(new cLive(i)));
            }
            TESTS_ASSERT_EQUAL(cLive::s_live, 100);
            for (int i = 0; i < 100; i++)
            {
                TESTS_ASSERT_EQUAL(arr[i].getCounter().getValue(), 1);
            }
        }
        TESTS_ASSERT_EQUAL(cLive::s_live, 0);
#endif
    }

    void test_list()
    {
        cNode::s_live = 0;
        // copy: head = head->next frees the old head, which owns 'next'
        {
            cSmartPtr<cNode> head(new cNode(1));
            head->m_next = cSmartPtr<cNode>(new cNode(2));
            head->m_next->m_next = cSmartPtr<cNode>(new cNode(3));
            TESTS_ASSERT_EQUAL(cNode::s_live, 3);
            head = head->m_next;
            TESTS_ASSERT_EQUAL(cNode::s_live, 2);
            TESTS_ASSERT_EQUAL(head->m_v, 2);
            TESTS_ASSERT_EQUAL(head->m_next->m_v, 3);
            TESTS_ASSERT_EQUAL(head.getCounter().getValue(), 1);
        }
        TESTS_ASSERT_EQUAL(cNode::s_live, 0);
#ifdef XSTL_HAS_CXX11
        // move: the same, and the node moved from is the one being freed
        {
            cSmartPtr<cNode> head(new cNode(1));
            head->m_next = cSmartPtr<cNode>(new cNode(2));
            head->m_next->m_next = cSmartPtr<cNode>(new cNode(3));
            head = t_move(head->m_next);
            TESTS_ASSERT_EQUAL(cNode::s_live, 2);
            TESTS_ASSERT_EQUAL(head->m_v, 2);
            TESTS_ASSERT_EQUAL(head->m_next->m_v, 3);
            head = t_move(head->m_next);
            TESTS_ASSERT_EQUAL(cNode::s_live, 1);
            TESTS_ASSERT_EQUAL(head->m_v, 3);
            TESTS_ASSERT_EQUAL(head->m_next.isEmpty(), true);
        }
        TESTS_ASSERT_EQUAL(cNode::s_live, 0);
#endif
        // assigning a raw pointer which replaces the last reference
        {
            cSmartPtr<cNode> head(new cNode(1));
            head->m_next = cSmartPtr<cNode>(new cNode(2));
            head = new cNode(9);
            TESTS_ASSERT_EQUAL(cNode::s_live, 1);
            TESTS_ASSERT_EQUAL(head->m_v, 9);
        }
        TESTS_ASSERT_EQUAL(cNode::s_live, 0);
    }

    void test_last_release()
    {
#ifdef SMARTPTR_TEST_RELEASE
        // Every thread holds a reference; main releases its own first, so the
        // workers drop the last references concurrently.
        for (int round = 0; round < 200; round++)
        {
            cLive::s_live = 0;
            int go = 0;
            int done = 0;
            cSmartPtr<cLive> shared(new cLive(1));
            cSmartPtrRelease* t[STRESS_THREADS];
            int i;
            for (i = 0; i < STRESS_THREADS; i++)
            {
                t[i] = new cSmartPtrRelease(shared, &go, &done);
                t[i]->start();
            }
            shared = cSmartPtr<cLive>();
            TESTS_ASSERT_EQUAL(cLive::s_live, 1);
            __atomic_store_n(&go, 1, __ATOMIC_RELEASE);
            while (__atomic_load_n(&done, __ATOMIC_ACQUIRE) != STRESS_THREADS) {}
            TESTS_ASSERT_EQUAL(cLive::s_live, 0);
            for (i = 0; i < STRESS_THREADS; i++)
            {
                t[i]->wait();
                delete t[i];
            }
            TESTS_ASSERT_EQUAL(cLive::s_live, 0);
        }
#endif
    }

    void test_threads()
    {
        cLive::s_live = 0;
        cSmartPtr<cLive> shared(new cLive(3));
        {
            cSmartPtrStress* t[STRESS_THREADS];
            int i;
            for (i = 0; i < STRESS_THREADS; i++)
            {
                t[i] = new cSmartPtrStress(shared);
            }
            for (i = 0; i < STRESS_THREADS; i++)
            {
                t[i]->start();
            }
            for (i = 0; i < STRESS_THREADS; i++)
            {
                t[i]->wait();
            }
            for (i = 0; i < STRESS_THREADS; i++)
            {
                TESTS_ASSERT_EQUAL(t[i]->m_sum > 0, true);
                delete t[i];
            }
        }
        TESTS_ASSERT_EQUAL(shared.getCounter().getValue(), 1);
        TESTS_ASSERT_EQUAL(cLive::s_live, 1);
        shared = cSmartPtr<cLive>();
        TESTS_ASSERT_EQUAL(cLive::s_live, 0);

        // The last reference is dropped by a thread
        cSmartPtr<cLive> last(new cLive(4));
        cSmartPtrStress* t = new cSmartPtrStress(last);
        last = cSmartPtr<cLive>();
        t->start();
        t->wait();
        delete t;
        TESTS_ASSERT_EQUAL(cLive::s_live, 0);
    }

    void test_normal()
    {
        A* a_obj = new A();
        int member = a_obj->getMember();
        cSmartPtr<A> object2(a_obj, SMARTPTR_DESTRUCT_DELETE);
        cSmartPtr<A> object1(object2);

        TESTS_ASSERT_EQUAL(member, object2->getMember());
        TESTS_ASSERT_EQUAL(member, object1->getMember());

        A* obj1 = object1;
        A* obj2 = object2;
        TESTS_ASSERT_EQUAL(obj1, obj2);
    };


    // Perform the test
    virtual void test()
    {
        // Init random generator.
        for (uint i = 0; i < 100; i++) cOSRand::rand();
        test_normal();
        test_empty();
        test_no_allocation();
        test_refcount();
        test_assign_pointer();
        test_move();
        test_list();
        test_threads();
        test_last_release();
    };

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};


// Instance test object
cTestSmartPtr g_globalTestSmartPtr;

