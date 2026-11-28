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
 * test_exception.cpp
 *
 * cException: owned message buffers through throw/catch, copy, assignment,
 * clone and nested exceptions (an ASan build catches alloc/dealloc mismatches
 * and double frees); t_abs on the minimum integer.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/exceptions.h"
#include "xStl/data/string.h"
#include "xStl/utils/algorithm.h"
#include "tests.h"

#include <limits.h>

namespace {

bool messageIs(cException& e, const character* expected)
{
    return cString(e.getMessage()) == cString(expected);
}

void thrower(const character* msg)
{
    XSTL_THROW(cException, msg, 7);
}

}

class cTestException : public cTestObject
{
public:
    virtual void test()
    {
        // Throw/catch by reference and by value (copy of an owned message).
        XSTL_TRY
        {
            thrower(XSTL_STRING("owned message"));
            TESTS_ASSERT(false);
        }
        XSTL_CATCH(cException& e)
        {
            TESTS_ASSERT(messageIs(e, XSTL_STRING("owned message")));
            TESTS_ASSERT_EQUAL(e.getID(), 7);
        }
        bool caught = false;
        XSTL_TRY
        {
            thrower(XSTL_STRING("by value"));
        }
        XSTL_CATCH(cException e)
        {
            caught = true;
            TESTS_ASSERT(messageIs(e, XSTL_STRING("by value")));
        }
        TESTS_ASSERT(caught);

        // Copy, assignment (owned -> owned, static -> owned, owned -> static,
        // self) and clone.
        {
            cException a(__FILE__, __LINE__, XSTL_STRING("first"), 1);
            cException b(__FILE__, __LINE__, XSTL_STRING("second message"), 2);
            cException stat(__FILE__, __LINE__, (uint32)EXCEPTION_OUT_OF_RANGE);
            cException copy(a);
            TESTS_ASSERT(messageIs(copy, XSTL_STRING("first")));
            b = a;
            TESTS_ASSERT(messageIs(b, XSTL_STRING("first")));
            TESTS_ASSERT_EQUAL(b.getID(), 1);
            stat = a;
            TESTS_ASSERT(messageIs(stat, XSTL_STRING("first")));
            a = cException(__FILE__, __LINE__, (uint32)EXCEPTION_OUT_OF_RANGE);
            TESTS_ASSERT(messageIs(copy, XSTL_STRING("first")));
            cException& self = b;
            b = self;
            TESTS_ASSERT(messageIs(b, XSTL_STRING("first")));
            cException* cl = b.clone();
            TESTS_ASSERT(messageIs(*cl, XSTL_STRING("first")));
            delete cl;
        }

        // Nested: throw from a handler while another exception is alive.
        bool outer = false;
        XSTL_TRY
        {
            XSTL_TRY
            {
                thrower(XSTL_STRING("inner"));
            }
            XSTL_CATCH(cException& inner)
            {
                cException saved(inner);
                XSTL_TRY
                {
                    thrower(XSTL_STRING("nested"));
                }
                XSTL_CATCH(cException& nested)
                {
                    TESTS_ASSERT(messageIs(nested, XSTL_STRING("nested")));
                    TESTS_ASSERT(messageIs(inner, XSTL_STRING("inner")));
                }
                TESTS_ASSERT(messageIs(saved, XSTL_STRING("inner")));
                XSTL_RETHROW;
            }
        }
        XSTL_CATCH(cException& e)
        {
            outer = true;
            TESTS_ASSERT(messageIs(e, XSTL_STRING("inner")));
        }
        TESTS_ASSERT(outer);

        // t_abs: ordinary values unchanged, minimum does not overflow.
        TESTS_ASSERT_EQUAL(t_abs(-5), 5);
        TESTS_ASSERT_EQUAL(t_abs(5), 5);
        TESTS_ASSERT_EQUAL(t_abs(0), 0);
        TESTS_ASSERT(t_abs(-5.5) == 5.5);
        TESTS_ASSERT(t_abs(-5000000000LL) == 5000000000LL);
        TESTS_ASSERT_EQUAL(t_abs(INT_MIN), INT_MIN);
        TESTS_ASSERT_EQUAL(t_abs(-INT_MAX), INT_MAX);
    }

    virtual cString getName() { return __FILE__; }
};

cTestException g_globalTestException;
