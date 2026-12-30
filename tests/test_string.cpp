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
 * test_string.cpp
 *
 * Test the cString class.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/list.h"
#include "xStl/data/char.h"
#include "xStl/data/string.h"
#include "xStl/data/wildcardMatcher.h"
#include "xStl/stream/memoryStream.h"
#include "xStl/except/trace.h"
#include "xStl/os/os.h"
#include "xStl/os/thread.h"
#include "../../xStl/tests/tests.h"


/** @brief The strings of one thread of test_shared_threads(). */
struct cSharingThread
{
    /** The string which all the threads read and copy. */
    const cString* source;
    /** This thread's own copy, which shares the buffer. */
    cString* own;
    bool failed;
};

/** @brief Read, copy, write and destroy strings which share one buffer. */
static void* sharingRoutine(void* argument)
{
    cSharingThread& thread = *static_cast<cSharingThread*>(argument);
    const cString& source = *thread.source;
    const character* text = static_cast<const cString*>(thread.own)->getBuffer();
    for (uint i = 0; i < 2000; i++)
    {
        cString copy((i & 1) ? source : *thread.own);
        cString changed(copy);
        switch (i % 6)
        {
        case 0: changed += XSTL_CHAR('!'); break;
        case 1: changed.makeUpper(); break;
        case 2: changed[0] = XSTL_CHAR('!'); break;
        case 3: changed.getBuffer()[0] = 0; changed.rearrangeStringVector(); break;
        case 4: changed.concat(source); break;
        default: changed.rearrangeStringVector(); break;
        }
        if (copy != source || (changed == source) != (i % 6 == 5) ||
            cChar::strcmp(text, static_cast<const cString&>(source).getBuffer()) != 0)
        {
            thread.failed = true;
        }
    }
    // The last owner frees the buffer, on any thread
    delete thread.own;
    return NULL;
}

class cTestString : public cTestObject
{
public:
    static const character ABC[];

    void test_constructor()
    {
        static const character EMPTY[] = XSTL_STRING("Empty");
        static const character EMPTYA[] = XSTL_STRING("EmptyA");
        static const character EMPTYAE[] = XSTL_STRING("EmptyAE");

        cString empty;
        cString emptyString(EMPTY);
        cString emptyChar(XSTL_CHAR('E'));
        cString number(10, 16);
        cString copy(number);
        cString cat;
        cat+= empty;
        TESTS_ASSERT_EQUAL(cat, XSTL_STRING(""));
        TESTS_ASSERT_EQUAL(cChar::strcmp(cat.getBuffer(), XSTL_STRING("")), 0);
        cat+= emptyString;
        TESTS_ASSERT_EQUAL(cat, emptyString);
        TESTS_ASSERT_EQUAL(cChar::strcmp(cat.getBuffer(), emptyString.getBuffer()), 0);
        TESTS_ASSERT_EQUAL(cChar::strcmp(cat.getBuffer(), EMPTY), 0);
        cat = cat + number;
        cString result(EMPTYA);
        TESTS_ASSERT_EQUAL(cat, result);
        TESTS_ASSERT_EQUAL(cChar::strcmp(cat.getBuffer(), result.getBuffer()), 0);
        TESTS_ASSERT_EQUAL(cChar::strcmp(cat.getBuffer(), EMPTYA), 0);

        TESTS_ASSERT_EQUAL(copy, number);
        TESTS_ASSERT_EQUAL(cChar::strcmp(copy.getBuffer(), number.getBuffer()), 0);
        TESTS_ASSERT_EQUAL(cChar::strcmp(copy.getBuffer(), XSTL_STRING("A")), 0);

        cat+= emptyChar;
        result = EMPTYAE;
        TESTS_ASSERT_EQUAL(cat, result);
        TESTS_ASSERT_EQUAL(cChar::strcmp(cat.getBuffer(), result.getBuffer()), 0);
        TESTS_ASSERT_EQUAL(cChar::strcmp(cat.getBuffer(), EMPTYAE), 0);
    }

    void test_mid()
    {
        cString abc(ABC);
        cString m(abc.mid(0, abc.length()));
        TESTS_ASSERT_EQUAL(abc, m);
        TESTS_ASSERT_EQUAL(cChar::strcmp(abc.getBuffer(), m.getBuffer()), 0);
        m = abc.mid(0, 0x100);
        TESTS_ASSERT_EQUAL(abc, m);
        TESTS_ASSERT_EQUAL(cChar::strcmp(abc.getBuffer(), m.getBuffer()), 0);
        m = abc.mid(0, 0);
        cString result;
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("")), 0);
        m = abc.mid(3, 0);
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("")), 0);
        m = abc.mid(0x100, 0x100);
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("")), 0);
        m = abc.mid(0, 1);
        TESTS_ASSERT_EQUAL(m, cString(XSTL_STRING("a")));
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("a")), 0);
        m = abc.mid(0, 3);
        TESTS_ASSERT_EQUAL(m, cString(XSTL_STRING("abc")));
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("abc")), 0);
        m = abc.mid(24, 1);
        TESTS_ASSERT_EQUAL(m, cString(XSTL_STRING("y")));
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("y")), 0);
        m = abc.mid(24, 3);
        TESTS_ASSERT_EQUAL(m, cString(XSTL_STRING("yz")));
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("yz")), 0);
    }

    void test_left()
    {
        cString abc(ABC);
        cString m = abc.left(0);
        cString result;
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("")), 0);
        m = abc.left(0x100);
        TESTS_ASSERT_EQUAL(m, abc);
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), abc.getBuffer()), 0);

        m = abc.left(0x1);
        result = XSTL_STRING("a");
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::stricmp(m.getBuffer(), XSTL_STRING("A")), 0);

        m = abc.left(0x4);
        result = XSTL_STRING("abcd");
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::stricmp(m.getBuffer(), XSTL_STRING("ABCD")), 0);
    }

    void test_find()
    {
        cString empty;
        TESTS_ASSERT_EQUAL(empty.find("Bla bla"), 0);
        cString a = XSTL_STRING("A simple string used for find command");
        TESTS_ASSERT_EQUAL(a.find(XSTL_STRING("Not here")), a.length());
        TESTS_ASSERT_EQUAL(a.find(XSTL_STRING("i")), 3);
        TESTS_ASSERT_EQUAL(a.find(XSTL_STRING("im")), 3);
        TESTS_ASSERT_EQUAL(a.find(XSTL_STRING("i"), 4), 12);

        cString shortString = XSTL_STRING("ABC");
        TESTS_ASSERT_EQUAL(shortString.find(XSTL_STRING("Not here")), shortString.length());
        shortString = "c";
        TESTS_ASSERT_EQUAL(shortString.find(XSTL_STRING("Not here")), shortString.length());
        TESTS_ASSERT_EQUAL(shortString.find(XSTL_STRING("CD")), shortString.length());
        TESTS_ASSERT_EQUAL(shortString.find(XSTL_STRING("cd")), shortString.length());
        TESTS_ASSERT_EQUAL(shortString.find(XSTL_STRING("c")), 0);
        TESTS_ASSERT_EQUAL(shortString.find(XSTL_STRING("C")), shortString.length());

        // Reverse find
        TESTS_ASSERT_EQUAL(empty.rfind("Bla bla"), 0);
        // a = XSTL_STRING("A simple string used for find command");
        TESTS_ASSERT_EQUAL(a.rfind(XSTL_STRING("Not here")), a.length());
        TESTS_ASSERT_EQUAL(a.rfind(XSTL_STRING("i")), 26);
        TESTS_ASSERT_EQUAL(a.rfind(XSTL_STRING("im")), 3);
        TESTS_ASSERT_EQUAL(a.rfind(XSTL_STRING("i"), 25), 12);
        TESTS_ASSERT_EQUAL(a.rfind(XSTL_STRING("blabla"), 2), a.length());
        TESTS_ASSERT_EQUAL(a.rfind(XSTL_STRING("blabla"), 0), a.length());
        TESTS_ASSERT_EQUAL(a.rfind(XSTL_STRING("A "), 2), 0);

        shortString = XSTL_STRING("ABC");
        TESTS_ASSERT_EQUAL(shortString.rfind(XSTL_STRING("Not here")), shortString.length());
        shortString = "c";
        TESTS_ASSERT_EQUAL(shortString.rfind(XSTL_STRING("Not here")), shortString.length());
        TESTS_ASSERT_EQUAL(shortString.rfind(XSTL_STRING("CD")), shortString.length());
        TESTS_ASSERT_EQUAL(shortString.rfind(XSTL_STRING("cd")), shortString.length());
        TESTS_ASSERT_EQUAL(shortString.rfind(XSTL_STRING("c")), 0);
        TESTS_ASSERT_EQUAL(shortString.rfind(XSTL_STRING("C")), shortString.length());
    };

    void test_split()
    {
        cString a = XSTL_STRING("1DIV2DIV3DIV4DIV5");
        cList<cString> d = a.split(XSTL_STRING("DIV"));
        TESTS_ASSERT_EQUAL(d.length(), 5);
        unsigned int counter = 0;
        for (cList<cString>::iterator i = d.begin(); i != d.end(); i++)
        {
            cString ob = *i;
            TESTS_ASSERT_EQUAL(ob.length(), 1);
            TESTS_ASSERT_EQUAL(ob[0], (char)('1' + (counter++)));
            TESTS_ASSERT_EQUAL(ob[1], 0);
        }
    }

    /** @brief Read empty strings without allocation and isolate every writable buffer. */
    void test_empty_storage()
    {
        const cString empty;
        const cString copy(empty);
        TESTS_ASSERT(empty.m_buffer == NULL && copy.m_buffer == NULL);
        TESTS_ASSERT_EQUAL(copy[0], 0);
        TESTS_ASSERT_EQUAL(copy.getBuffer()[0], 0);
        TESTS_ASSERT_EQUAL(copy.getASCIIstring()[0], 0);
        TESTS_ASSERT_EQUAL(copy.getUnicodeString()[0], 0);
        TESTS_ASSERT(empty == copy && copy == "");
        TESTS_ASSERT(empty.m_buffer == NULL && copy.m_buffer == NULL);
        cString a(empty), b(copy);
        a.rearrangeStringVector();
        a += b;
        TESTS_ASSERT(a.m_buffer == NULL);
        character* first = a.getBuffer(4);
        character* second = b.getBuffer(4);
        TESTS_ASSERT(first != second);
        first[0] = XSTL_CHAR('x');
        first[1] = 0;
        first[2] = XSTL_CHAR('y');
        first[3] = 0;
        a.rearrangeStringVector();
        TESTS_ASSERT_EQUAL(a, "x");
        TESTS_ASSERT_EQUAL(second[0], 0);
        TESTS_ASSERT_EQUAL(copy[0], 0);
        b += a;
        TESTS_ASSERT_EQUAL(b, "x");
        b = empty;
        TESTS_ASSERT(b.m_buffer == NULL);
        b[0] = 0;
        TESTS_ASSERT(b.m_buffer != NULL);
        b = empty;
        b += XSTL_CHAR('b');
        TESTS_ASSERT_EQUAL(b, "b");
        a = empty;
        a += b;
        TESTS_ASSERT_EQUAL(a, b);
        const cString paged(XSTL_STRING(""), 17);
        TESTS_ASSERT(paged.m_buffer != NULL);
        TESTS_ASSERT_EQUAL(paged.m_buffer->getPageSize(), 17);
        TESTS_ASSERT_EQUAL(cString::pad(empty, 3), "   ");
    }

    /** @brief Self-append must copy a terminated source even when the array grows. */
    void test_self_append()
    {
        cString value;
        value += value;
        TESTS_ASSERT_EQUAL(value.length(), 0);
        TESTS_ASSERT_EQUAL(value.getBuffer()[0], 0);
        value = XSTL_STRING("x");
        value += value;
        TESTS_ASSERT_EQUAL(value, "xx");
        TESTS_ASSERT_EQUAL(value.length(), 2);
        TESTS_ASSERT_EQUAL(value.getBuffer()[2], 0);
        cString text(XSTL_STRING("0123456789abcdef"), 1);
        text.concat(text);
        TESTS_ASSERT_EQUAL(text, "0123456789abcdef0123456789abcdef");
        TESTS_ASSERT_EQUAL(text.length(), 32);
        TESTS_ASSERT_EQUAL(text.getBuffer()[32], 0);

        // A raw write ends at the first NUL after rearrangeStringVector.
        character* buffer = value.getBuffer(4);
        buffer[0] = XSTL_CHAR('a');
        buffer[1] = 0;
        buffer[2] = XSTL_CHAR('b');
        buffer[3] = 0;
        value.rearrangeStringVector();
        value += value;
        TESTS_ASSERT_EQUAL(value, "aa");
        TESTS_ASSERT_EQUAL(value.length(), 2);
        TESTS_ASSERT_EQUAL(value.getBuffer()[2], 0);
        #ifdef XSTL_UNICODE
        cString wide((character)0x05d0);
        wide += (character)0x03b2;
        wide += wide;
        TESTS_ASSERT_EQUAL(wide.length(), 4);
        TESTS_ASSERT_EQUAL(wide[2], (character)0x05d0);
        TESTS_ASSERT_EQUAL(wide[3], (character)0x03b2);
        TESTS_ASSERT_EQUAL(wide[4], 0);
        #endif
    }

    /** @brief Copies take the characters, not the room which a writer reserved. */
    void test_reserved_buffers()
    {
        cString reserved(XSTL_STRING("abc"), 17);
        reserved.getBuffer(200);
        TESTS_ASSERT(reserved.m_buffer->getSize() == 200);

        const cString copy(reserved);
        cString assigned(XSTL_STRING("a longer previous value"));
        assigned = reserved;
        TESTS_ASSERT_EQUAL(copy.m_buffer->getSize(), 4);
        TESTS_ASSERT_EQUAL(assigned.m_buffer->getSize(), 4);
        TESTS_ASSERT_EQUAL(assigned.m_buffer->getPageSize(), 17);
        TESTS_ASSERT_EQUAL(assigned.length(), 3);
        TESTS_ASSERT_EQUAL(assigned, "abc");
        TESTS_ASSERT_EQUAL(assigned[3], 0);

        const cString& alias = assigned;
        assigned = alias;
        TESTS_ASSERT_EQUAL(assigned, "abc");
        TESTS_ASSERT_EQUAL(assigned.length(), 3);

        cString joined(XSTL_STRING("x"));
        joined.concat(reserved);
        TESTS_ASSERT_EQUAL(joined, "xabc");
        TESTS_ASSERT_EQUAL(joined.length(), 4);
        TESTS_ASSERT_EQUAL(joined.getBuffer()[4], 0);

        reserved += XSTL_CHAR('d');
        TESTS_ASSERT_EQUAL(reserved, "abcd");
        TESTS_ASSERT_EQUAL(reserved.length(), 4);
        reserved.getBuffer(100);
        reserved += reserved;
        TESTS_ASSERT_EQUAL(reserved, "abcdabcd");
        TESTS_ASSERT_EQUAL(reserved.length(), 8);
        TESTS_ASSERT_EQUAL(reserved.left(2), "ab");
        TESTS_ASSERT_EQUAL(reserved.left(100), reserved);
        TESTS_ASSERT_EQUAL(reserved.left(-1), "");

        assigned = cString();
        TESTS_ASSERT(assigned.m_buffer == NULL);
        TESTS_ASSERT_EQUAL(assigned.length(), 0);
    }

    /** @brief Equality compares the lengths and the characters; the order is
     *         that of compare(). */
    void test_equality()
    {
        // Equal strings in buffers of different sizes
        const cString left(XSTL_STRING("addEventListener"));
        cString right(XSTL_STRING("addEventListener"), 1000);
        right.getBuffer(500);
        TESTS_ASSERT(left == right && right == left && !(left != right));
        TESTS_ASSERT(left >= right && left <= right);
        TESTS_ASSERT_EQUAL(left.compare(right), cString::EqualTo);

        // Prefixes, a difference at each end and case
        const cString prefix(XSTL_STRING("addEvent"));
        TESTS_ASSERT(left != prefix && prefix != left);
        TESTS_ASSERT_EQUAL(prefix.compare(left), cString::LowerThan);
        TESTS_ASSERT_EQUAL(left.compare(prefix), cString::GreaterThan);
        TESTS_ASSERT(left != cString(XSTL_STRING("AddEventListener")));
        TESTS_ASSERT(left != cString(XSTL_STRING("addEventListeneR")));
        TESTS_ASSERT(left != cString(XSTL_STRING("addEventListene!")));

        // The two representations of the empty string
        const cString empty;
        const cString paged(XSTL_STRING(""), 17);
        TESTS_ASSERT(empty.m_buffer == NULL && paged.m_buffer != NULL);
        TESTS_ASSERT(empty == paged && paged == empty && empty == empty);
        TESTS_ASSERT(empty != left && left != empty);
        TESTS_ASSERT(paged != left && left != paged);

        #ifdef XSTL_UNICODE
        // Characters which differ only above the low byte
        const cString alef((character)0x05d0);
        const cString other((character)0x04d0);
        TESTS_ASSERT(alef != other);
        TESTS_ASSERT(alef == cString((character)0x05d0));
        #endif
    }

#ifdef XSTL_HAS_CXX11
    /** @brief A move takes the buffer and leaves a usable empty string. */
    void test_move()
    {
        cString source(XSTL_STRING("moved"), 17);
        const character* characters = static_cast<const cString&>(source).getBuffer();

        cString target(t_move(source));
        TESTS_ASSERT(static_cast<const cString&>(target).getBuffer() == characters);
        TESTS_ASSERT_EQUAL(target, "moved");
        TESTS_ASSERT_EQUAL(target.length(), 5);
        check_moved_from(source);

        cString assigned(XSTL_STRING("previous value"));
        assigned = t_move(target);
        TESTS_ASSERT(static_cast<const cString&>(assigned).getBuffer() == characters);
        TESTS_ASSERT_EQUAL(assigned, "moved");
        TESTS_ASSERT_EQUAL(assigned.m_buffer->getPageSize(), 17);
        check_moved_from(target);

        cString& alias = assigned;
        assigned = t_move(alias);
        TESTS_ASSERT_EQUAL(assigned, "moved");

        cString empty;
        assigned = t_move(empty);
        TESTS_ASSERT_EQUAL(assigned.length(), 0);
        check_moved_from(empty);

        // Arrays move their elements when they grow
        cArray<cString> array;
        array.append(cString(XSTL_STRING("first")));
        const character* first = static_cast<const cString&>(array[0]).getBuffer();
        for (uint i = 0; i < 1000; i++)
            array.append(cString(i));
        TESTS_ASSERT(static_cast<const cString&>(array[0]).getBuffer() == first);
        TESTS_ASSERT_EQUAL(array[1000], "999");
    }

    /** @brief A moved-from string is an empty string. */
    void check_moved_from(cString& value)
    {
        TESTS_ASSERT(value.m_buffer == NULL);
        TESTS_ASSERT_EQUAL(value.length(), 0);
        TESTS_ASSERT_EQUAL(static_cast<const cString&>(value).getBuffer()[0], 0);
        TESTS_ASSERT_EQUAL(value, cString());
        cString copy(value);
        copy += XSTL_CHAR('c');
        TESTS_ASSERT_EQUAL(copy, "c");
        value += copy;
        TESTS_ASSERT_EQUAL(value, "c");
        value = XSTL_STRING("");
        TESTS_ASSERT_EQUAL(value.length(), 0);
    }

    static const character* buffer(const cString& value) { return value.getBuffer(); }

    /** @brief Modify one of two strings which share a buffer and check that the
     *         other one, and a pointer taken from it, are unchanged. */
    template <class Modify>
    void check_copy_on_write(Modify modify, const cString& expected)
    {
        const character* const MIXED = XSTL_STRING("  Mixed  Case  ");
        // Once with the modified string as the copy, once as the original
        for (int side = 0; side < 2; side++)
        {
            cString* original = new cString(MIXED, 17);
            cString* copy = new cString(*original);
            TESTS_ASSERT(buffer(*original) == buffer(*copy));
            TESTS_ASSERT_EQUAL(original->m_buffer->m_references, 2);

            cString* modified = side ? original : copy;
            cString* other = side ? copy : original;
            const character* kept = buffer(*other);
            modify(*modified);

            TESTS_ASSERT_EQUAL(*modified, expected);
            TESTS_ASSERT_EQUAL(modified->length(), expected.length());
            TESTS_ASSERT(buffer(*other) == kept);
            TESTS_ASSERT_EQUAL(*other, MIXED);
            // A written buffer may keep the shared one until it goes
            delete modified;
            TESTS_ASSERT_EQUAL(other->m_buffer->m_references, 1);
            TESTS_ASSERT_EQUAL(cChar::strcmp(kept, MIXED), 0);
            delete other;
        }
    }

    /** @brief Every member which writes takes a private buffer first. */
    void test_copy_on_write()
    {
        const cString MIXED(XSTL_STRING("  Mixed  Case  "));
        check_copy_on_write([](cString& v) { v.getBuffer()[0] = XSTL_CHAR('x'); v.rearrangeStringVector(); },
                            XSTL_STRING("x Mixed  Case  "));
        check_copy_on_write([](cString& v) { character* p = v.getBuffer(100); p[2] = 0; v.rearrangeStringVector(); },
                            XSTL_STRING("  "));
        check_copy_on_write([](cString& v) { v[0] = XSTL_CHAR('x'); }, XSTL_STRING("x Mixed  Case  "));
        check_copy_on_write([](cString& v) { v.concat(cString(XSTL_STRING("!"))); }, MIXED + XSTL_STRING("!"));
        check_copy_on_write([](cString& v) { v.concat(v); }, MIXED + MIXED);
        check_copy_on_write([](cString& v) { v += cString(XSTL_STRING("!")); }, MIXED + XSTL_STRING("!"));
        check_copy_on_write([](cString& v) { v += XSTL_STRING("!"); }, MIXED + XSTL_STRING("!"));
        check_copy_on_write([](cString& v) { v += XSTL_CHAR('!'); }, MIXED + XSTL_STRING("!"));
        check_copy_on_write([](cString& v) { v += buffer(v); }, MIXED + MIXED);
        check_copy_on_write([](cString& v) { v << (int32)7; }, MIXED + XSTL_STRING("7"));
        check_copy_on_write([](cString& v) { v.makeUpper(); }, XSTL_STRING("  MIXED  CASE  "));
        check_copy_on_write([](cString& v) { v.makeLower(); }, XSTL_STRING("  mixed  case  "));
        check_copy_on_write([](cString& v) { v.trim(); }, XSTL_STRING("Mixed  Case"));
        check_copy_on_write([](cString& v) { v.trimAllSpaces(); }, XSTL_STRING("Mixed Case"));
        check_copy_on_write([](cString& v) { v.replace(XSTL_STRING("Case"), XSTL_STRING("Text")); },
                            XSTL_STRING("  Mixed  Text  "));
        check_copy_on_write([](cString& v) { v = XSTL_STRING("other"); }, XSTL_STRING("other"));
        check_copy_on_write([](cString& v) { v = cString(); }, XSTL_STRING(""));
        check_copy_on_write([](cString& v)
        {
            const cString stored(XSTL_STRING("read"));
            cMemoryStream stream;
            stored.serialize(stream);
            stream.seek(0, basicInput::IO_SEEK_SET);
            v.deserialize(stream);
        }, XSTL_STRING("read"));

        // A rearrange without a write keeps sharing
        cString shared(MIXED);
        shared.rearrangeStringVector();
        TESTS_ASSERT(buffer(shared) == buffer(MIXED));
        TESTS_ASSERT_EQUAL(shared.length(), MIXED.length());

        // Operations which read do not copy the buffer
        TESTS_ASSERT_EQUAL(shared.find(XSTL_STRING("Case")), 9);
        TESTS_ASSERT_EQUAL(shared.compare(MIXED), cString::EqualTo);
        TESTS_ASSERT_EQUAL(buffer(cString::pad(MIXED, 3)), buffer(MIXED));
        TESTS_ASSERT(buffer(shared) == buffer(MIXED));
    }

    /** @brief A string whose buffer may be written is not shared, and const
     *         pointers stay valid across non-const reads. */
    void test_writable_buffers()
    {
        // A writer may hold the pointer across a copy
        cString written(XSTL_STRING("abc"));
        character* writer = written.getBuffer(8);
        const cString copy(written);
        cString assigned;
        assigned = written;
        writer[0] = XSTL_CHAR('x');
        TESTS_ASSERT_EQUAL(copy, "abc");
        TESTS_ASSERT_EQUAL(assigned, "abc");
        TESTS_ASSERT(buffer(copy) != buffer(written) && buffer(assigned) != buffer(written));
        // ... until the writer is done
        written.rearrangeStringVector();
        TESTS_ASSERT(buffer(cString(written)) == buffer(written));

        // Room asked from a shared or an empty string reads as zeros
        cString grown(XSTL_STRING("ab"));
        const cString sharer(grown);
        cString fresh;
        const character* room = grown.getBuffer(8);
        const character* freshRoom = fresh.getBuffer(8);
        for (uint i = 0; i < 8; i++)
        {
            TESTS_ASSERT_EQUAL(room[i], (i < 2) ? sharer[(int)i] : cChar::getNullCharacter());
            TESTS_ASSERT_EQUAL(freshRoom[i], cChar::getNullCharacter());
        }

        // The same for a reference from operator []
        character& reference = written[1];
        const cString second(written);
        reference = XSTL_CHAR('y');
        TESTS_ASSERT_EQUAL(second, "xbc");
        TESTS_ASSERT_EQUAL(written, "xyc");

        // A const pointer survives a non-const read of a shared string, also
        // after every other owner is gone
        cString* owner = new cString(XSTL_STRING("kept"));
        cString reader(*owner);
        const character* kept = buffer(reader);
        TESTS_ASSERT_EQUAL(reader[0], XSTL_CHAR('k'));
        TESTS_ASSERT(buffer(reader) != kept);
        delete owner;
        TESTS_ASSERT_EQUAL(cChar::strcmp(kept, XSTL_STRING("kept")), 0);
        cString moved(t_move(reader));
        TESTS_ASSERT_EQUAL(cChar::strcmp(kept, XSTL_STRING("kept")), 0);
        // and is released by the next new value or append
        moved += XSTL_CHAR('!');
        TESTS_ASSERT(moved.m_buffer->m_previous == NULL);
        TESTS_ASSERT_EQUAL(moved, "kept!");

        // The same with a non-const getBuffer()
        owner = new cString(XSTL_STRING("kept"));
        cString other(*owner);
        kept = buffer(other);
        other.getBuffer()[0] = XSTL_CHAR('K');
        delete owner;
        TESTS_ASSERT_EQUAL(cChar::strcmp(kept, XSTL_STRING("kept")), 0);
        other.rearrangeStringVector();
        TESTS_ASSERT_EQUAL(other, "Kept");

        // A const pointer of an original survives changes of its copies
        const cString original(XSTL_STRING("original"));
        const character* pointer = buffer(original);
        for (uint i = 0; i < 4; i++)
        {
            cString change(original);
            change[0] = XSTL_CHAR('X');
            change += original;
        }
        TESTS_ASSERT(buffer(original) == pointer);
        TESTS_ASSERT_EQUAL(cChar::strcmp(pointer, XSTL_STRING("original")), 0);

        // The empty string with a buffer of its own page size
        const cString paged(XSTL_STRING(""), 17);
        cString empty(paged);
        TESTS_ASSERT(buffer(empty) == buffer(paged));
        TESTS_ASSERT(empty == cString() && empty == paged);
        empty += XSTL_CHAR('e');
        TESTS_ASSERT_EQUAL(empty, "e");
        TESTS_ASSERT_EQUAL(empty.m_buffer->getPageSize(), 17);
        TESTS_ASSERT_EQUAL(paged.length(), 0);
    }

#endif // XSTL_HAS_CXX11

    /** @brief Different strings which share a buffer are independent objects
     *         on different threads. */
    void test_shared_threads()
    {
        enum { THREADS = 4 };
        for (uint round = 0; round < 4; round++)
        {
            cString* source = new cString(XSTL_STRING("shared between threads"));
            const cString kept(*source);
            cSharingThread arguments[THREADS];
            for (uint i = 0; i < THREADS; i++)
            {
                arguments[i].source = &kept;
                arguments[i].own = new cString(*source);
                arguments[i].failed = false;
            }
            delete source;
            cThread threads[THREADS];
            for (uint i = 0; i < THREADS; i++)
                threads[i].execute(sharingRoutine, &arguments[i]);
            for (uint i = 0; i < THREADS; i++)
                threads[i].wait();
            for (uint i = 0; i < THREADS; i++)
                TESTS_ASSERT(!arguments[i].failed);
            TESTS_ASSERT_EQUAL(kept, "shared between threads");
            TESTS_ASSERT_EQUAL(kept.m_buffer->m_references, 1);
        }
    }

    void test_string_buffers()
    {
        const cString input("cat");
        TESTS_ASSERT_EQUAL(cString::pad(input, 5), "cat  ");
        TESTS_ASSERT_EQUAL(cString::pad(input, 5, XSTL_CHAR('0')), "cat00");
        TESTS_ASSERT_EQUAL(cString::pad(input, 4, XSTL_CHAR('.')), "cat.");
        TESTS_ASSERT_EQUAL(cString::pad(input, 2), input);
        TESTS_ASSERT_EQUAL(cString::pad(input, 10, 0), input);
        TESTS_ASSERT_EQUAL(cString::pad(cString(), 4096, XSTL_CHAR('x')).length(), 4096);
        TESTS_ASSERT_EQUAL(input.find("", MAX_UINT), 3);
        TESTS_ASSERT_EQUAL(input.rfind(""), 3);
        TESTS_ASSERT_EQUAL(cString((int32)-15, 16), "-F");
        TESTS_ASSERT_EQUAL(cString((int64)(-9223372036854775807LL - 1)), "-9223372036854775808");
        TESTS_ASSERT_EQUAL(cString((uint32)0), "0");
        TESTS_ASSERT_EQUAL(cString((uint32)0xFA, 16), "FA");
        TESTS_ASSERT_EQUAL(cString((uint64)-1, 2).length(), 64);
        TESTS_ASSERT_EQUAL(cString((uint64)-1), "18446744073709551615");

        cString text("aaaaa");
        TESTS_ASSERT_EQUAL(text.replace("aa", "b"), "bba");
        TESTS_ASSERT_EQUAL(text.replace("b", "bb"), "bbbba");
        TESTS_ASSERT_EQUAL(text.replace("b", ""), "a");
        TESTS_ASSERT_EQUAL(text.replace("", "x"), "a");
        TESTS_ASSERT_EQUAL(text.replace("a", "a"), "a");
        text = "aba";
        TESTS_ASSERT_EQUAL(text.replace("a", text), "abababa");
        TESTS_ASSERT_EQUAL(text.replace(text, "x"), "x");

        cList<cString> words = cString("::a::::").split("::");
        TESTS_ASSERT_EQUAL(words.length(), 4);
        cList<cString>::iterator word = words.begin();
        TESTS_ASSERT_EQUAL(*word, "");
        ++word;
        TESTS_ASSERT_EQUAL(*word, "a");
        ++word;
        TESTS_ASSERT_EQUAL(*word, "");
        ++word;
        TESTS_ASSERT_EQUAL(*word, "");
        TESTS_ASSERT_EQUAL(input.split("").length(), 1);
    }

    void test_operator_LZ()
    {
        cString temp = XSTL_STRING("TEMP");
        TESTS_ASSERT_EQUAL(temp[0], XSTL_CHAR('T'));
        TESTS_ASSERT_EQUAL(temp[1], XSTL_CHAR('E'));
        TESTS_ASSERT_EQUAL(temp[2], XSTL_CHAR('M'));
        TESTS_ASSERT_EQUAL(temp[3], XSTL_CHAR('P'));

        uint32 position = 4;
        character nil = temp[position];
        TESTS_ASSERT_EQUAL(nil, cChar::getNullCharacter());
    }

    // makeUpper() and makeLower() cover every character, also of a long
    // string (they take its length once, not per character)
    void test_case()
    {
        cString mixed = XSTL_STRING("aBc1 Z;");
        TESTS_ASSERT(cString(mixed).makeUpper() == XSTL_STRING("ABC1 Z;"));
        TESTS_ASSERT(cString(mixed).makeLower() == XSTL_STRING("abc1 z;"));

        static const uint LONG_LENGTH = 1000000;
        static const character PATTERN[] = XSTL_STRING("aBcD");
        character* buffer = new character[LONG_LENGTH + 1];
        for (uint i = 0; i < LONG_LENGTH; i++)
            buffer[i] = PATTERN[i % 4];
        buffer[LONG_LENGTH] = cChar::getNullCharacter();
        cString text(buffer);
        delete[] buffer;
        TESTS_ASSERT_EQUAL(text.length(), LONG_LENGTH);
        text.makeLower();
        for (uint i = 0; i < LONG_LENGTH; i += 4)
        {
            TESTS_ASSERT_EQUAL(text[i], XSTL_CHAR('a'));
            TESTS_ASSERT_EQUAL(text[i + 3], XSTL_CHAR('d'));
        }
        text.makeUpper();
        TESTS_ASSERT_EQUAL(text[1], XSTL_CHAR('B'));
        TESTS_ASSERT_EQUAL(text[LONG_LENGTH - 1], XSTL_CHAR('D'));
        TESTS_ASSERT_EQUAL(text.length(), LONG_LENGTH);
    }

    void test_right()
    {
        cString abc(ABC);
        cString m = abc.right(0);
        cString result;
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), XSTL_STRING("")), 0);
        m = abc.right(0x100);
        TESTS_ASSERT_EQUAL(m, abc);
        TESTS_ASSERT_EQUAL(cChar::strcmp(m.getBuffer(), abc.getBuffer()), 0);

        m = abc.right(0x1);
        result = XSTL_STRING("z");
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::stricmp(m.getBuffer(), XSTL_STRING("Z")), 0);

        m = abc.right(0x4);
        result = XSTL_STRING("wxyz");
        TESTS_ASSERT_EQUAL(m, result);
        TESTS_ASSERT_EQUAL(cChar::stricmp(m.getBuffer(), XSTL_STRING("WXYZ")), 0);
    }

    void test_wildcard()
    {
        // Complete words
        TESTS_ASSERT(cWildcardMatcher::match("", "**"));
        TESTS_ASSERT(cWildcardMatcher::match("aBcDe", "a**?cd*", false));
        TESTS_ASSERT(!cWildcardMatcher::match("blabla1", "blabla"));
        TESTS_ASSERT(!cWildcardMatcher::match("abc", "*a?"));
        TESTS_ASSERT(cWildcardMatcher::match("blabla", "blabla"));
        TESTS_ASSERT(cWildcardMatcher::match("blabla", "bLaBlA", false));
        TESTS_ASSERT(!cWildcardMatcher::match("blabla", "blaBla"));
        TESTS_ASSERT(!cWildcardMatcher::match("blabla", ""));
        TESTS_ASSERT(!cWildcardMatcher::match("blabla", "blabla1"));
        TESTS_ASSERT(!cWildcardMatcher::match("blabla", "blaBla1", false));
        // Patterns
        TESTS_ASSERT(cWildcardMatcher::match("blabla", "bla*"));
        TESTS_ASSERT(cWildcardMatcher::match("bla", "bla*"));
        TESTS_ASSERT(cWildcardMatcher::match("blaBLablBLAbl", "bla*"));
        TESTS_ASSERT(cWildcardMatcher::match("BlaBLablBLAbl", "bla*", false));
        TESTS_ASSERT(!cWildcardMatcher::match("bl", "bla*"));
        TESTS_ASSERT(!cWildcardMatcher::match("Bla", "bla*"));
        // Begin patterns
        TESTS_ASSERT(cWildcardMatcher::match("bla", "*bla"));
        TESTS_ASSERT(cWildcardMatcher::match("abla", "*bla"));
        TESTS_ASSERT(cWildcardMatcher::match("aabla", "*bla"));
        TESTS_ASSERT(cWildcardMatcher::match("aaaaaabla", "*bla"));
        TESTS_ASSERT(!cWildcardMatcher::match("aaaaaabl", "*bla"));
        TESTS_ASSERT(!cWildcardMatcher::match("abl", "*bla"));
        TESTS_ASSERT(!cWildcardMatcher::match("bl", "*bla"));
        // Complicate patterns
        TESTS_ASSERT(cWildcardMatcher::match("blaABCDblaABCD1", "bla*bla*1"));
        TESTS_ASSERT(cWildcardMatcher::match("blabla1", "bla*bla*1"));
        TESTS_ASSERT(!cWildcardMatcher::match("blabca1", "bla*bla*1"));
    }

    void test_trim()
    {
        cString temp;
        // Trim test
        temp = "bla bla   bla  blab"; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "bla bla   bla  blab");
        temp = ""; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "");
        temp = "a"; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "a");
        temp = " a"; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "a");
        temp = "    a a"; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "a a");
        temp = "        a          a"; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "a          a");
        temp = "a "; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "a");
        temp = "a a       "; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "a a");
        temp = "a          a        "; temp.trim();
        TESTS_ASSERT_EQUAL(temp, "a          a");

        // Test trim all spaces
        temp = "bla bla bla blab"; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "bla bla bla blab");
        temp = ""; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "");
        temp = "a"; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "a");
        temp = " a"; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "a");
        temp = "    a a"; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "a a");
        temp = "a "; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "a");
        temp = "a a       "; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "a a");

        temp = "        a          a"; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "a a");
        temp = "a          a        "; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "a a");
        temp = "bla bla   bla  blab"; temp.trimAllSpaces();
        TESTS_ASSERT_EQUAL(temp, "bla bla bla blab");
    }

    // Perform the test
    virtual void test()
    {
        test_wildcard();
        test_right();
        test_mid();
        test_constructor();
        test_operator_LZ();
        test_find();
        test_split();
        test_empty_storage();
        test_self_append();
        test_reserved_buffers();
        test_equality();
        #ifdef XSTL_HAS_CXX11
        test_move();
        test_copy_on_write();
        test_writable_buffers();
        #endif
        test_shared_threads();
        test_string_buffers();
        test_left();
        test_trim();
        test_case();
    };

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

const character cTestString::ABC[] = XSTL_STRING("abcdefghijklmnopqrstuvwxyz");

// Instance test object
cTestString g_globalTestString;

