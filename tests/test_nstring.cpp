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
 * test_nstring.cpp
 *
 * Test the cNString class.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <math.h>
#include "xStl/types.h"
#include "xStl/data/list.h"
#include "xStl/data/string.h"
#include "xStl/data/nstring.h"
#include "xStl/data/hash.h"
#include "xStl/except/trace.h"
#include "../../xStl/tests/tests.h"

#define T(c) do { bool ok_ = (c); if (!ok_) { fprintf(stderr, "test_nstring.cpp:%d: %s\n", __LINE__, #c); } TESTS_ASSERT(ok_); } while (0)

class cTestNString : public cTestObject
{
public:
    static cNString snp(const char* fmt, long long v)
    {
        char b[80];
        int n = snprintf(b, sizeof(b), fmt, v);
        return cNString(b, (uint)n);
    }

    static cNString snpu(unsigned long long v)
    {
        char b[80];
        int n = snprintf(b, sizeof(b), "%llu", v);
        return cNString(b, (uint)n);
    }

    static bool terminated(const cNString& s)
    {
        return s.getBuffer()[s.length()] == '\0';
    }

    void test_construct()
    {
        cNString e;
        T(e.length() == 0 && e.isEmpty() && terminated(e));
        T(cNString((const char*)NULL).isEmpty());
        cNString a("abc");
        T(a.length() == 3 && strcmp(a.getBuffer(), "abc") == 0);
        T(cNString("abcdef", 3) == cNString("abc"));
        T(cNString('x') == cNString("x"));
        T(cNString('\0').length() == 1);
        cNString c(a);
        T(c == a);
        c = "zz";
        T(c.length() == 2 && terminated(c));
        cNString& alias = c;
        c = alias;
        T(c == cNString("zz"));
        c = c.getBuffer(); // aliasing assignment from const char*
        T(c == cNString("zz"));
    }

    void test_embedded_nul()
    {
        const char raw[] = {'a', 0, 'b', 0, 0, 'c'};
        cNString s(raw, sizeof(raw));
        T(s.length() == 6 && terminated(s));
        T(memcmp(s.getBuffer(), raw, 6) == 0);
        cNString t(raw, 5);
        T(s.compare(t) == cNString::GreaterThan);
        T(t.compare(s) == cNString::LowerThan);
        T(s != t);
        T(t < s);
        cNString sum = t + cNString("c", 1);
        T(sum.length() == 6 && sum == s);
        T((s + s).length() == 12);
        T(s.find(cNString("b\0\0", 3)) == 2);
        T(s.find('c') == 5);
        T(s.find(cNString("\0", 1), 2) == 3);
        T(s.rfind(cNString("\0", 1)) == 4);
        T(s.mid(1, 3) == cNString("\0b\0", 3));
        T(s.mid(1, 3).length() == 3);
        T(s.left(2).length() == 2 && s.right(2).length() == 2);
        cNString u(s);
        u += '\0';
        T(u.length() == 7 && u[6] == '\0');
        cNString v;
        v << cNString("x\0y", 3) << '\0' << "z";
        T(v.length() == 5);
        T(v.toString().length() == 1); // cString stops at the NUL
    }

    void test_all_bytes()
    {
        char all[256];
        for (int i = 0; i < 256; i++) all[i] = (char)i;
        cNString s(all, 256);
        T(s.length() == 256 && terminated(s));
        for (int i = 0; i < 256; i++)
        {
            T((unsigned char)s[i] == (unsigned)i);
            T(s.find((char)i) == (uint)i);
            T(s.rfind((char)i) == (uint)i);
        }
        cNString copy(s);
        T(copy == s && memcmp(copy.getBuffer(), all, 256) == 0);
        cNString moved(static_cast<cNString&&>(copy));
        T(moved == s);
        // byte order is unsigned
        T(cNString("\x7f") < cNString("\x80"));
        T(cNString("\x80") < cNString("\xff"));
    }

    void test_inline_boundary()
    {
        T(sizeof(void*) != 8 || sizeof(cNString) == 32);
        for (uint n = 0; n <= 40; n++)
        {
            cNString s;
            for (uint i = 0; i < n; i++) s += (char)('a' + i % 26);
            T(s.length() == n && terminated(s));
            cNString d(s.getBuffer(), n);
            T(d == s);
            cNString m(static_cast<cNString&&>(d));
            T(m == s && d.isEmpty() && terminated(d));
            d = m;
            T(d == s);
            cNString f = cNString::dup('q', n);
            T(f.length() == n && terminated(f));
            for (uint i = 0; i < n; i++) T(f[(int)i] == 'q');
        }
        cNString s15(cNString::dup('x', 15));
        const char* before = s15.getBuffer();
        s15 += 'y'; // 16: moves to the heap
        T(s15.getBuffer() != before && s15.length() == 16 && s15[15] == 'y');
        s15.changeLength(3);
        T(s15 == cNString("xxx") && terminated(s15));
        s15.clear();
        T(s15.isEmpty() && terminated(s15));
    }

    void test_integers()
    {
        const int32 i32[] = {0, 1, -1, INT_MIN, INT_MAX};
        for (unsigned i = 0; i < 5; i++)
            T(cNString(i32[i]) == snp("%lld", i32[i]));
        const int64 i64[] = {0, 1, -1, LLONG_MIN, LLONG_MAX, (int64)INT_MIN - 1};
        for (unsigned i = 0; i < 6; i++)
            T(cNString(i64[i]) == snp("%lld", i64[i]));
        const uint64 u64[] = {0, 1, 0xffffffffull, ~0ull};
        for (unsigned i = 0; i < 4; i++)
            T(cNString(u64[i]) == snpu(u64[i]));
        T(cNString((uint32)4294967295u) == cNString("4294967295"));
        // cNString(const cString&)
        T(cNString(cString(XSTL_STRING("hello"))) == cNString("hello"));
        T(cNString(cString()).length() == 0);
        // other bases against cString
        const uint bases[] = {2, 8, 16, 36};
        for (unsigned b = 0; b < 4; b++)
        {
            for (unsigned i = 0; i < 5; i++)
            {
                T(cNString::fromString(cString(i32[i], bases[b])) == cNString(i32[i], bases[b]));
                T(cNString(cString(i32[i], bases[b])) == cNString(i32[i], bases[b]));
            }
            for (unsigned i = 0; i < 6; i++)
            {
                T(cNString::fromString(cString(i64[i], bases[b])) == cNString(i64[i], bases[b]));
            }
            for (unsigned i = 0; i < 4; i++)
            {
                T(cNString::fromString(cString(u64[i], bases[b])) == cNString(u64[i], bases[b]));
                T(cNString::fromString(cString((uint32)u64[i], bases[b])) == cNString((uint32)u64[i], bases[b]));
            }
        }
        T(cNString(255, 16) == cNString("FF"));
        T(cNString(-5, 2) == cNString("-101"));
        cNString s;
        s << -3 << " " << (uint32)7 << " " << (int64)-9 << " " << (uint64)11;
        T(s == cNString("-3 7 -9 11"));
    }

    void test_substrings()
    {
        cNString abc("abcdef");
        T(abc.mid(0, 100) == abc);
        T(abc.mid(2, 2) == cNString("cd"));
        T(abc.mid(2, 0).isEmpty() && abc.mid(2, -1).isEmpty());
        T(abc.mid(6, 1).isEmpty() && abc.mid(100, 100).isEmpty());
        T(abc.mid(5, 100) == cNString("f"));
        T(abc.mid(1, INT_MAX) == cNString("bcdef"));
        T(abc.mid(MAX_UINT, 5).isEmpty());
        T(abc.part(1, 3) == cNString("bc"));
        T(abc.part(3, 1).isEmpty() && abc.part(2, 2).isEmpty());
        T(abc.part(4, 100) == cNString("ef"));
        T(abc.left(2) == cNString("ab") && abc.left(100) == abc && abc.left(0).isEmpty());
        T(abc.left(-1).isEmpty());
        T(abc.right(2) == cNString("ef") && abc.right(100) == abc && abc.right(0).isEmpty());
        T(abc.right(-3).isEmpty());
    }

    void test_edit()
    {
        cNString s("hello");
        s.concat(cNString(" world"));
        T(s == cNString("hello world"));
        s.concat(s);
        T(s == cNString("hello worldhello world"));
        s.appendBytes(s.getBuffer(), 5);
        T(s == cNString("hello worldhello worldhello"));
        s = "abc";
        s.insert(1, "XY");
        T(s == cNString("aXYbc"));
        s.insert(0, "_").insert(100, "!");
        T(s == cNString("_aXYbc!"));
        s.insert(2, s);
        T(s == cNString("_a_aXYbc!XYbc!"));
        s.remove(1, 2);
        T(s == cNString("_aXYbc!XYbc!"));
        s.remove(100, 1);
        s.remove(10, 100);
        T(s == cNString("_aXYbc!XYb"));
        s.remove(0, 0);
        s.remove(0, 100);
        T(s.isEmpty() && terminated(s));

        cNString r("a-b-c-");
        T(r.replace("-", "--") == cNString("a--b--c--"));
        T(r.replace("--", "-") == cNString("a-b-c-"));
        T(r.replace("x", "y") == cNString("a-b-c-"));
        T(r.replace("", "y") == cNString("a-b-c-"));
        T(r.replace("-", "") == cNString("abc"));
        cNString q("aaa");
        T(q.replace("a", "aa") == cNString("aaaaaa")); // terminates
        cNString u("  \t x y \t ");
        T(u.trim() == cNString("x y"));
        T(cNString("   ").trim().isEmpty());
        T(cNString("").trim().isEmpty());
        T(cNString("x").trim() == cNString("x"));
        T(cNString("aB1\xe9z").makeUpper() == cNString("AB1\xe9Z"));
        T(cNString("aB1\xc9Z").makeLower() == cNString("ab1\xc9z"));
        cNString g;
        g.reserve(100);
        T(g.isEmpty());
        g.changeLength(4, 'k');
        T(g == cNString("kkkk"));
        g.changeLength(6);
        T(g.length() == 6 && g[4] == 0 && g[5] == 0 && terminated(g));
        g.changeLength(1);
        T(g == cNString("k"));
        char* w = g.getBuffer();
        w[0] = 'z';
        T(g == cNString("z"));
    }

    void test_compare_find()
    {
        cNString a("abc");
        T(a.compare("abc") == cNString::EqualTo);
        T(a.compare("abd") == cNString::LowerThan);
        T(a.compare("abb") == cNString::GreaterThan);
        T(a.compare("ab") == cNString::GreaterThan);
        T(a.compare("abcd") == cNString::LowerThan);
        T(a.compare(cNString("abc")) == cNString::EqualTo);
        T(a.icompare("ABC") == cNString::EqualTo);
        T(a.icompare("ABD") == cNString::LowerThan);
        T(a.icompare(cNString("AB")) == cNString::GreaterThan);
        T(cNString("A").compare("a") == cNString::LowerThan);
        T(cNString("B") < cNString("a")); // byte order, not case-insensitive
        T(a == cNString("abc") && a != cNString("abd"));
        T(a <= cNString("abc") && a >= cNString("abc") && a < cNString("b") && a > cNString("aa"));
        T(!(a < a) && !(a > a));

        cNString h("abcabcab");
        T(h.find("ab") == 0 && h.find("ab", 1) == 3 && h.find("ab", 7) == MAX_UINT);
        T(h.find("ca") == 2 && h.find("zz") == MAX_UINT && h.find("abcabcabc") == MAX_UINT);
        T(h.find("", 3) == 3 && h.find("", 8) == 8 && h.find("", 9) == MAX_UINT);
        T(h.find('c') == 2 && h.find('c', 3) == 5 && h.find('c', 6) == MAX_UINT && h.find('z') == MAX_UINT);
        T(h.find('a', 8) == MAX_UINT);
        T(h.rfind("ab") == 6 && h.rfind("ab", 5) == 3 && h.rfind("ab", 0) == 0);
        T(h.rfind("ca", 1) == MAX_UINT && h.rfind("zz") == MAX_UINT);
        T(h.rfind("") == 8 && h.rfind("", 2) == 2);
        T(h.rfind('a') == 6 && h.rfind('a', 5) == 3 && h.rfind('z') == MAX_UINT);
        T(cNString().rfind('a') == MAX_UINT && cNString().find("a") == MAX_UINT);
        T(h.findLastOf("bc") == 7 && h.findLastOf("c") == 5 && h.findLastOf("c", 4) == 2);
        T(h.findLastOf("z") == MAX_UINT && h.findLastOf("") == MAX_UINT && h.findLastOf("a", 0) == 0);
        T(cNString().findLastOf("a") == MAX_UINT);
    }

    void test_split_dup_pad()
    {
        cList<cNString> p = cNString("a=1&b=2&c").split("&");
        T(p.length() == 3);
        cList<cNString>::iterator it = p.begin();
        T(*it == cNString("a=1")); ++it;
        T(*it == cNString("b=2")); ++it;
        T(*it == cNString("c"));
        T(cNString("abc").split("&").length() == 1);
        T(cNString("").split("&").length() == 1);
        T(cNString("abc").split("").length() == 1);
        T(cNString("&a&").split("&").length() == 3);
        T(cNString("a--b").split("--").length() == 2);
        T(cNString::dup("ab", 3) == cNString("ababab"));
        T(cNString::dup("ab", 0).isEmpty());
        T(cNString::dup('z', 3) == cNString("zzz"));
        T(cNString::pad("ab", 5) == cNString("ab   "));
        T(cNString::pad("ab", 5, '.') == cNString("ab..."));
        T(cNString::pad("abcdef", 3) == cNString("abcdef"));
    }

    void test_operators()
    {
        cNString a("ab");
        T((a + "cd") == cNString("abcd"));
        T((a + 'c') == cNString("abc"));
        T((a + cNString("x")) == cNString("abx"));
        T(("x" + a) == cNString("xab"));
        T(('x' + a) == cNString("xab"));
        a += "cd"; a += 'e'; a += cNString("f");
        T(a == cNString("abcdef"));
        T(a == "abcdef");
        T(a[0] == 'a' && a[5] == 'f' && a[6] == '\0');
        a[0] = 'Z';
        T(a == cNString("Zbcdef"));
        const cNString& ca = a;
        T(ca[1] == 'b');
        T((a << "!" << '?' << 5) == cNString("Zbcdef!?5"));
    }

    void test_move()
    {
        cNString shortS("hi");
        cNString longS(cNString::dup('L', 100));
        cNString m1(static_cast<cNString&&>(shortS));
        T(m1 == cNString("hi") && shortS.isEmpty() && terminated(shortS));
        cNString m2(static_cast<cNString&&>(longS));
        T(m2.length() == 100 && longS.isEmpty() && terminated(longS));
        shortS += "reuse";
        longS += "reuse2";
        T(shortS == cNString("reuse") && longS == cNString("reuse2"));
        cNString m3;
        m3 = static_cast<cNString&&>(m2);
        T(m3.length() == 100 && m2.isEmpty() && terminated(m2));
        m3 = static_cast<cNString&&>(m1);
        T(m3 == cNString("hi") && m1.isEmpty());
        cNString m4("x");
        m4 = static_cast<cNString&&>(m3);
        T(m4 == cNString("hi") && m3.isEmpty());
        cNString& self = m4;
        m4 = static_cast<cNString&&>(self);
        T(m4 == cNString("hi"));
    }

    void test_format()
    {
        const double vals[] = {0.0, -0.0, 1e300, -1e300, 1.5, NAN, INFINITY, -INFINITY};
        for (unsigned i = 0; i < 8; i++)
        {
            char b[512];
            int n = snprintf(b, sizeof(b), "%f", vals[i]);
            T(cNString::format("%f", vals[i]) == cNString(b, (uint)n));
        }
        T(cNString::format("%s-%d-%c", "ab", 42, 'z') == cNString("ab-42-z"));
        T(cNString::format("%s", "").isEmpty());
        cNString s("pre:");
        s.appendFormat("%05d", 42).appendFormat("|%s", "x");
        T(s == cNString("pre:00042|x"));
        // longer than 4 KB
        cNString big = cNString::dup('x', 5000);
        cNString f = cNString::format("[%s]", big.getBuffer());
        T(f.length() == 5002 && f[0] == '[' && f[5001] == ']' && terminated(f));
        cNString g("head");
        g.appendFormat("%s%s", big.getBuffer(), big.getBuffer());
        T(g.length() == 10004 && terminated(g) && g.left(4) == cNString("head"));
        T(cNString::format("%.4096d", 1).length() == 4096);
    }

    void test_conversion()
    {
        char raw[256];
        for (int i = 1; i < 256; i++) raw[i - 1] = (char)i;
        raw[255] = 0;
        cNString bytes(raw, 255);
        T(bytes.toString() == cString(raw));
        for (int i = 1; i < 256; i++)
        {
            char one[2] = {(char)i, 0};
            cString legacy(one);
            cNString viaTo = cNString(one).toString() == legacy ? cNString("ok") : cNString("bad");
            T(viaTo == cNString("ok"));
            cSArray<char> a = legacy.getASCIIstring();
            T(cNString::fromString(legacy) == cNString(a.getBuffer()));
        }
        cString wide(XSTL_STRING("plain text"));
        T(cNString::fromString(wide) == cNString("plain text"));
        T(cNString::fromString(cString()).isEmpty());
        T(cNString("plain text").toString() == wide);
    }

    void test_hash()
    {
        // FNV-1a 64 folded: empty string is the folded offset basis
        uint64 basis = 14695981039346656037ull;
        T(cHashFunction(cNString(), 256) == (uint)((basis ^ (basis >> 32)) % 256));
        T(cHashFunction(cNString("abc"), 256) == cHashFunction(cNString("abc", 3), 256));
        T(cHashFunction(cNString("abc"), 256) < 256);
        // permutations must not collide as a plain byte sum would
        const char* perms[] = {"abc", "acb", "bac", "bca", "cab", "cba"};
        uint seen[6];
        for (unsigned i = 0; i < 6; i++)
        {
            seen[i] = cHashFunction(cNString(perms[i]), 1u << 20);
            for (unsigned k = 0; k < i; k++) T(seen[i] != seen[k]);
        }
        // spread of 1000 keys over 256 buckets
        bool used[256];
        memset(used, 0, sizeof(used));
        unsigned distinct = 0;
        for (int i = 0; i < 1000; i++)
        {
            uint b = cHashFunction(cNString::format("key%d", i), 256);
            T(b < 256);
            if (!used[b]) { used[b] = true; distinct++; }
        }
        T(distinct >= 230);
        // bytes above 0x7f hash as unsigned bytes
        T(cHashFunction(cNString("\xff"), 1000) == cHashFunction(cNString("\xff", 1), 1000));
        cHash<cNString, int> h;
        h.append(cNString("one"), 1);
        h.append(cNString("two"), 2);
        T(h.hasKey("one") && !h.hasKey("three"));
        T(h[cNString("two")] == 2);
    }

    void test_overflow()
    {
        cNString s("abc");
        const uint huge = (uint)MAX_UINT32;
        TESTS_EXCEPTION(s.reserve(huge));
        TESTS_EXCEPTION(s.changeLength(huge));
        TESTS_EXCEPTION(s.appendBytes("x", huge));
        TESTS_EXCEPTION(s.appendBytes("x", (uint)0xFFFFFFFEu)); // 3 + that reaches 2^32
        TESTS_EXCEPTION(cNString::dup("ab", huge));
        TESTS_EXCEPTION(cNString::dup('x', huge));
        TESTS_EXCEPTION(cNString::pad("a", huge));
        TESTS_EXCEPTION(cNString("x", huge));
        TESTS_EXCEPTION(s.insert(1, cNString::dup('y', 10)); s.appendBytes("x", huge));
        s = "abc";
        T(s == cNString("abc") && terminated(s)); // untouched after the throws
        TESTS_EXCEPTION(s.reserve(huge));
        T(s == cNString("abc") && terminated(s) && s.length() == 3);
        s += "d";
        T(s == cNString("abcd"));
    }

    void test_integer_overloads()
    {
        T(cNString((size_t)1) == "1" && cNString(1L) == "1" && cNString(1UL) == "1");
        T(cNString(1LL) == "1" && cNString(1ULL) == "1" && cNString((unsigned short)1) == "1");
        T(cNString((short)-1) == "-1" && cNString((signed char)-2) == "-2" && cNString((unsigned char)200) == "200");
        T(cNString(0) == "0" && cNString(0, 16) == "0" && cNString(-1L, 16) == "-1");
        T(cNString((size_t)255, 16) == "FF");
        cNString s;
        s << (size_t)1 << ' ' << 1L << ' ' << 1UL << ' ' << 1LL << ' ' << 1ULL << ' '
          << (unsigned short)1 << ' ' << (short)-1 << ' ' << 0 << ' ' << 1u << ' '
          << (unsigned char)7 << ' ' << (signed char)-7;
        T(s == "1 1 1 1 1 1 -1 0 1 7 -7");
        T(cNString(LONG_MIN) == snp("%lld", LONG_MIN));
        T(cNString(ULONG_MAX) == snpu(ULONG_MAX));
    }

    void test_terminated_after_mutators()
    {
        cNString s("seed text");
        s.concat("x"); T(terminated(s));
        s.appendBytes("yy", 2); T(terminated(s));
        s.insert(2, "II"); T(terminated(s));
        s.remove(1, 3); T(terminated(s));
        s.replace("x", "XXXX"); T(terminated(s));
        s.trim(); T(terminated(s));
        s.makeUpper(); T(terminated(s));
        s.makeLower(); T(terminated(s));
        s += 'c'; T(terminated(s));
        s += "str"; T(terminated(s));
        s << "a" << 1; T(terminated(s));
        s.appendFormat("%d", 5); T(terminated(s));
        s.changeLength(40, 'f'); T(terminated(s));
        s.changeLength(5); T(terminated(s));
        s.reserve(500); T(terminated(s));
        s = "a"; T(terminated(s));
        s = cNString("b"); T(terminated(s));
        s.clear(); T(terminated(s));
        cNString h = cNString::dup('h', 40);
        h.remove(0, 39); T(terminated(h) && h.length() == 1);
        h.insert(1, cNString::dup('z', 40)); T(terminated(h));
        h.trim(); T(terminated(h));
    }

    void test_icompare_boundaries()
    {
        // 'Z' (0x5a) and 'z' (0x7a) fold to the same letter
        T(cNString("Z").icompare("z") == cNString::EqualTo);
        T(cNString("z").icompare("Z") == cNString::EqualTo);
        // '@' (0x40) sorts just below 'A', '`' (0x60) just below 'a', '[' above 'Z'
        T(cNString("@").icompare("a") == cNString::LowerThan);
        T(cNString("@").icompare("A") == cNString::LowerThan);
        T(cNString("`").icompare("a") == cNString::LowerThan);
        T(cNString("`").icompare("A") == cNString::LowerThan);
        T(cNString("[").icompare("Z") == cNString::LowerThan);
        T(cNString("[").icompare("z") == cNString::LowerThan);
        T(cNString("{").icompare("Z") == cNString::GreaterThan);
        T(cNString("A").icompare("`") == cNString::GreaterThan);
        T(cNString("a").icompare((const char*)NULL) == cNString::GreaterThan);
        T(cNString().icompare((const char*)NULL) == cNString::EqualTo);
        T(cNString().compare((const char*)NULL) == cNString::EqualTo);
        T(cNString("x").compare((const char*)NULL) == cNString::GreaterThan);
    }

    void test_self_heap()
    {
        cNString s = cNString::dup("0123456789", 3); // 30 bytes, on the heap
        s.concat(s);
        T(s.length() == 60 && s.left(30) == s.right(30) && terminated(s));
        for (int i = 0; i < 6; i++) s.concat(s); // keeps growing past the capacity
        T(s.length() == 60 * 64 && s.mid(60 * 63, 60) == s.left(60) && terminated(s));
        cNString t = cNString::dup("ab", 20);
        t.appendBytes(t.getBuffer() + 1, 30); // aliasing, forces a reallocation
        T(t.length() == 70 && t.mid(40, 30) == t.mid(1, 30) && terminated(t));
        cNString u = cNString::dup("xy", 20);
        u.insert(3, u);
        T(u.length() == 80 && u.mid(3, 40) == cNString::dup("xy", 20) && terminated(u));
        u.insert(u.length(), u);
        T(u.length() == 160 && u.left(80) == u.right(80));
        cNString r = cNString::dup("ab", 30);
        r.replace("ab", r.left(4)); // replacement aliases the subject
        T(r.length() == 120 && terminated(r) && r.left(4) == "abab");
        cNString q = cNString::dup("a-", 30);
        q.replace("-", q); // replacement is the whole (heap) string
        T(q.length() == 30 + 30 * 60 && terminated(q));
        cNString f = cNString::dup('f', 20);
        f.appendFormat("%s|%s", f.getBuffer(), f.getBuffer()); // arguments point into the string
        T(f.length() == 20 + 41 && f.mid(20, 20) == cNString::dup('f', 20) && f[40] == '|' && terminated(f));
    }

    virtual void test()
    {
        test_construct();
        test_embedded_nul();
        test_all_bytes();
        test_inline_boundary();
        test_integers();
        test_substrings();
        test_edit();
        test_compare_find();
        test_split_dup_pad();
        test_operators();
        test_move();
        test_format();
        test_conversion();
        test_hash();
        test_overflow();
        test_integer_overloads();
        test_terminated_after_mutators();
        test_icompare_boundaries();
        test_self_heap();
    }

    virtual cString getName() { return __FILE__; }
};

cTestNString g_globalTestNString;
