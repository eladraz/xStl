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
 * test_utf16.cpp
 *
 * Test the cString16 type, the UTF-16 <-> UTF-8 conversions and the CP1252 /
 * CP437 code pages.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include <stdio.h>
#include <string.h>
#include "xStl/types.h"
#include "xStl/data/utf16.h"
#include "xStl/data/codepage.h"
#include "xStl/except/trace.h"
#include "../../xStl/tests/tests.h"

#define T(c) do { bool ok_ = (c); if (!ok_) { fprintf(stderr, "test_utf16.cpp:%d: %s\n", __LINE__, #c); } TESTS_ASSERT(ok_); } while (0)

namespace {

// Decode a byte literal; returns the units, 'bad' is the invalid flag
cString16 dec(const char* bytes, uint n, bool* bad = NULL)
{
    return cString16::fromUtf8(bytes, n, bad);
}

#define DEC(lit, bad) dec(lit, (uint)(sizeof(lit) - 1), bad)

bool isUnits(const cString16& s, const char16* expect, uint n)
{
    if (s.length() != n)
        return false;
    for (uint i = 0; i < n; i++)
        if (s[i] != expect[i])
            return false;
    return s.getBuffer()[n] == 0;
}

} // anonymous namespace

class cTestUtf16 : public cTestObject
{
public:
    void test_string16()
    {
        cString16 e;
        T(e.isEmpty() && (e.length() == 0) && (e.getBuffer()[0] == 0));
        cString16 a(NULL);
        T(a.isEmpty());
        const char16 h[] = { 'h', 'i', 0 };
        cString16 b(h);
        T(b.length() == 2);
        b.append((char16)0x20AC);
        b.append(b);
        T(b.length() == 6);
        T(b[2] == 0x20AC && b[5] == 0x20AC && b.getBuffer()[6] == 0);
        cString16 slice(b);
        slice.append(slice.getBuffer() + 1, 4);
        T(slice.length() == 10 && slice[6] == 'i' && slice[7] == 0x20AC);
        slice.append(slice.getBuffer() + 9, 2);
        T(slice.length() == 12 && slice[10] == 'i' && slice[11] == 0);
        T(cUtf16::toUtf8(cString("abc")) == cNString("abc"));
#ifdef XSTL_UNICODE
        const character smile16[] = { (character)0xD83D, (character)0xDE00, 0 };
        const character smile32[] = { (character)0x1F600, 0 };
        cString smile(sizeof(character) == 2 ? smile16 : smile32);
        T(cUtf16::toUtf8(smile) == cNString("\xf0\x9f\x98\x80"));
#endif
        cString16 c(b);
        T(c == b);
        c.appendCodePoint(0x1F600);
        T(c != b);
        T((c.length() == 8) && (c[6] == 0xD83D) && (c[7] == 0xDE00));
        c.appendCodePoint(0xD800);      // surrogate code point
        c.appendCodePoint(0x110000);    // out of range
        T((c[8] == 0xFFFD) && (c[9] == 0xFFFD));
        bool threw = false;
        try { (void)c[10]; } catch (cException&) { threw = true; }
        T(threw);
        c.clear();
        T(c.isEmpty() && (c.getBuffer()[0] == 0));
        // Embedded NUL
        const char16 z[] = { 'a', 0, 'b' };
        cString16 d(z, 3);
        T((d.length() == 3) && (d[1] == 0) && (d.getBuffer()[3] == 0));
    }

    void test_utf8_valid()
    {
        bool bad = true;
        // 1, 2, 3 and 4 byte sequences
        cString16 s = DEC("A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80", &bad);
        const char16 e1[] = { 0x41, 0xE9, 0x20AC, 0xD83D, 0xDE00 };
        T(!bad && isUnits(s, e1, 5));
        // Boundaries
        s = DEC("\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xEF\xBF\xBF\xED\x9F\xBF"
                "\xEE\x80\x80\xF0\x90\x80\x80\xF4\x8F\xBF\xBF", &bad);
        T(!bad && (s.length() == 11) && (s[0] == 0x7F) && (s[1] == 0x80) &&
          (s[2] == 0x7FF) && (s[3] == 0x800) && (s[4] == 0xFFFF) &&
          (s[5] == 0xD7FF) && (s[6] == 0xE000) &&
          (s[7] == 0xD800) && (s[8] == 0xDC00) &&   // U+10000
          (s[9] == 0xDBFF) && (s[10] == 0xDFFF));   // U+10FFFF
        // Embedded NUL byte
        s = DEC("a\0b", &bad);
        T(!bad && (s.length() == 3) && (s[1] == 0));
        // Empty
        s = cString16::fromUtf8(NULL, 0, &bad);
        T(!bad && s.isEmpty());
    }

    void expectOne(const char* bytes, uint n, uint expectedUnits)
    {
        bool bad = false;
        cString16 s = dec(bytes, n, &bad);
        if (!(bad && (s.length() == expectedUnits)))
            fprintf(stderr, "invalid sequence len %u: bad=%d units=%u\n",
                    (unsigned)n, (int)bad, (unsigned)s.length());
        TESTS_ASSERT(bad && (s.length() == expectedUnits));
        for (uint i = 0; i < s.length(); i++)
            TESTS_ASSERT(s[i] == 0xFFFD);
    }

    void test_utf8_invalid()
    {
        bool bad;
        // Overlong encodings are rejected (each byte of the maximal subpart
        // handling below: C0/C1 never start a sequence)
        expectOne("\xC0\x80", 2, 2);                // overlong NUL
        expectOne("\xC1\xBF", 2, 2);                // overlong 0x7F
        expectOne("\xE0\x80\x80", 3, 3);            // overlong 3 byte
        expectOne("\xE0\x9F\xBF", 3, 3);            // overlong U+07FF
        expectOne("\xF0\x80\x80\x80", 4, 4);        // overlong 4 byte
        expectOne("\xF0\x8F\xBF\xBF", 4, 4);        // overlong U+FFFF
        // Encoded surrogates and above U+10FFFF
        expectOne("\xED\xA0\x80", 3, 3);            // U+D800
        expectOne("\xED\xBF\xBF", 3, 3);            // U+DFFF
        expectOne("\xF4\x90\x80\x80", 4, 4);        // U+110000
        expectOne("\xF5\x80\x80\x80", 4, 4);
        expectOne("\xF8\x88\x80\x80\x80", 5, 5);    // 5 byte form
        expectOne("\xFE", 1, 1);
        expectOne("\xFF", 1, 1);
        // Stray continuation bytes: one U+FFFD each
        expectOne("\x80", 1, 1);
        expectOne("\xBF\xBF", 2, 2);
        // Truncated sequences: one U+FFFD for the valid prefix
        expectOne("\xC3", 1, 1);
        expectOne("\xE2\x82", 2, 1);
        expectOne("\xF0\x9F\x98", 3, 1);
        expectOne("\xF0\x9F", 2, 1);
        // Broken sequence followed by valid text: the byte is reprocessed
        cString16 s = DEC("\xE2\x82" "A", &bad);
        T(bad && (s.length() == 2) && (s[0] == 0xFFFD) && (s[1] == 'A'));
        s = DEC("\xC3\xC3\xA9", &bad);
        T(bad && (s.length() == 2) && (s[0] == 0xFFFD) && (s[1] == 0xE9));
        s = DEC("\xF0\x9F\x98" "\xF0\x9F\x98\x80", &bad);
        T(bad && (s.length() == 3) && (s[0] == 0xFFFD) && (s[1] == 0xD83D));
        // The flag is reset by a good string
        s = DEC("ok", &bad);
        T(!bad);
    }

    void test_utf8_buffers()
    {
        const uint8 src[] = { 'a', 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80 };
        T(cUtf16::utf8ToUtf16(src, 8, NULL, 0) == 4);
        char16 dst[8];
        // Exactly fitting
        T(cUtf16::utf8ToUtf16(src, 8, dst, 4) == 4);
        T((dst[0] == 'a') && (dst[1] == 0x20AC) && (dst[3] == 0xDE00));
        // Too small: the pair is not split, the count is still complete
        dst[2] = dst[3] = 0x1234;
        T(cUtf16::utf8ToUtf16(src, 8, dst, 3) == 4);
        T((dst[0] == 'a') && (dst[1] == 0x20AC) && (dst[2] == 0x1234));
        T(cUtf16::utf8ToUtf16(src, 8, dst, 0) == 4);
        // Encode counts
        const char16 w[] = { 'a', 0x20AC, 0xD83D, 0xDE00 };
        T(cUtf16::utf16ToUtf8(w, 4, NULL, 0) == 8);
        uint8 out[8];
        memset(out, 0xEE, sizeof(out));
        T(cUtf16::utf16ToUtf8(w, 4, out, 7) == 8);
        T((out[0] == 'a') && (out[3] == 0xAC) && (out[4] == 0xEE));
        T(cUtf16::utf16ToUtf8(w, 4, out, 8) == 8);
        T(memcmp(out, src, 8) == 0);
        T(cUtf16::length(NULL) == 0);
        const char16 nz[] = { 'a', 'b', 0, 'c' };
        T(cUtf16::length(nz) == 2);
    }

    void test_utf16_to_utf8()
    {
        bool bad = true;
        cString16 s;
        s.append((char16)'A');
        s.append((char16)0xE9);
        s.append((char16)0x20AC);
        s.appendCodePoint(0x10FFFF);
        s.appendCodePoint(0x10000);
        cNString u = s.toUtf8(&bad);
        T(!bad);
        T(u.length() == 1 + 2 + 3 + 4 + 4);
        T(memcmp(u.getBuffer(), "A\xC3\xA9\xE2\x82\xAC\xF4\x8F\xBF\xBF"
                 "\xF0\x90\x80\x80", u.length()) == 0);
        // Round trip
        bool bad2;
        T(cString16::fromUtf8(u, &bad2) == s);
        T(!bad2);

        // Lone surrogates -> EF BF BD
        const char16 lowHigh[] = { 0xDC00, 'x', 0xD800 };
        cString16 l(lowHigh, 3);
        u = l.toUtf8(&bad);
        T(bad && (u.length() == 7));
        T(memcmp(u.getBuffer(), "\xEF\xBF\xBD" "x" "\xEF\xBF\xBD", 7) == 0);
        // High surrogate followed by non surrogate / reversed pair
        const char16 hn[] = { 0xD800, 'y', 0xDC00, 0xD800 };
        cString16 h(hn, 4);
        u = h.toUtf8(&bad);
        T(bad && (u.length() == 3 + 1 + 3 + 3));
        // A lone high surrogate at the end
        const char16 he[] = { 'z', 0xDBFF };
        u = cString16(he, 2).toUtf8(&bad);
        T(bad && (u.length() == 4));
        // Empty
        u = cString16().toUtf8(&bad);
        T(!bad && u.isEmpty());
        // Every BMP scalar value round-trips
        for (uint32 cp = 0; cp < 0x10000; cp++)
        {
            if ((cp >= 0xD800) && (cp <= 0xDFFF))
                continue;
            cString16 one;
            one.append((char16)cp);
            cNString e = one.toUtf8();
            T(cString16::fromUtf8(e) == one);
        }
    }

    void test_cp1255()
    {
        T(cCodePage::isSupported(1255));
        const uint8 bytes[] = { 0x41, 0xA4, 0xC0, 0xF9, 0xEC, 0xE5, 0xED, 0xFE };
        const char16 expected[] = { 0x41, 0x20AA, 0x05B0, 0x05E9, 0x05DC, 0x05D5, 0x05DD, 0x200F };
        char16 text[8];
        T(cCodePage::toUtf16(cCodePage::CP1255, bytes, 8, text, 8) == 8);
        uint8 back[8];
        T(cCodePage::fromUtf16(cCodePage::CP1255, text, 8, back, 8) == 8);
        for (uint i = 0; i < 8; i++)
            T((text[i] == expected[i]) && (back[i] == bytes[i]));
    }

    void test_cp1252()
    {
        const char16* t = cCodePage::getTable(cCodePage::CP1252);
        T((t[0] == 0) && (t[0x41] == 0x41) && (t[0x7F] == 0x7F));
        T((t[0x80] == 0x20AC) && (t[0x99] == 0x2122) && (t[0x9F] == 0x0178));
        T((t[0xA0] == 0xA0) && (t[0xE9] == 0xE9) && (t[0xFF] == 0xFF));
        // The undefined bytes map to the same code point
        T((t[0x81] == 0x81) && (t[0x8D] == 0x8D) && (t[0x8F] == 0x8F) &&
          (t[0x90] == 0x90) && (t[0x9D] == 0x9D));
        // All 256 entries are distinct and round-trip
        for (uint b = 0; b < 256; b++)
        {
            for (uint c = b + 1; c < 256; c++)
                T(t[b] != t[c]);
            uint8 back = 0;
            bool def = true;
            T(cCodePage::fromUtf16(cCodePage::CP1252, &t[b], 1, &back, 1,
                                   '?', false, &def) == 1);
            T((back == b) && !def);
        }
        // Strings
        const uint8 bytes[] = { 'H', 0x80, 0xE9, 0x81 };
        cString16 s = cCodePage::toString16(cCodePage::CP1252, bytes, 4);
        T((s.length() == 4) && (s[1] == 0x20AC) && (s[3] == 0x81));
        T(cCodePage::toString16(cCodePage::CP1252, bytes, 0).isEmpty());
        bool def;
        cNString n = cCodePage::fromString16(cCodePage::CP1252, s, '?', false,
                                             &def);
        T(!def && (n.length() == 4) && (memcmp(n.getBuffer(), bytes, 4) == 0));
    }

    void test_cp437()
    {
        const char16* t = cCodePage::getTable(cCodePage::CP437);
        T((t[0] == 0) && (t[0x1F] == 0x1F) && (t[0x7F] == 0x7F));
        T((t[0x80] == 0x00C7) && (t[0x81] == 0x00FC) && (t[0x9B] == 0x00A2));
        T((t[0xB0] == 0x2591) && (t[0xC4] == 0x2500) && (t[0xDB] == 0x2588));
        T((t[0xE1] == 0x00DF) && (t[0xEC] == 0x221E) && (t[0xFB] == 0x221A));
        T((t[0xFE] == 0x25A0) && (t[0xFF] == 0x00A0));
        for (uint b = 0; b < 256; b++)
        {
            for (uint c = b + 1; c < 256; c++)
                T(t[b] != t[c]);
            uint8 back = 0;
            bool def = true;
            T(cCodePage::fromUtf16(cCodePage::CP437, &t[b], 1, &back, 1,
                                   '?', false, &def) == 1);
            T((back == b) && !def);
        }
        // CP1252 characters CP437 does not have, and vice versa
        const char16 euro = 0x20AC;
        uint8 o = 0;
        bool def = false;
        T(cCodePage::fromUtf16(cCodePage::CP437, &euro, 1, &o, 1, '_', false,
                               &def) == 1);
        T(def && (o == '_'));
        const char16 box = 0x2500;
        def = false;
        T(cCodePage::fromUtf16(cCodePage::CP1252, &box, 1, &o, 1, '?', false,
                               &def) == 1);
        T(def && (o == '?'));
    }

    void test_fromUtf16_default()
    {
        // Unrepresentable BMP char, surrogate pair (one default char) and a
        // lone surrogate (one)
        const char16 w[] = { 'a', 0x4E2D, 'b', 0xD83D, 0xDE00, 'c', 0xDC00 };
        uint8 out[8];
        bool def = false;
        T(cCodePage::fromUtf16(cCodePage::CP1252, w, 7, NULL, 0, '?', false,
                               &def) == 6);
        T(def);
        T(cCodePage::fromUtf16(cCodePage::CP1252, w, 7, out, 8, '#', false,
                               &def) == 6);
        T(memcmp(out, "a#b#c#", 6) == 0);
        // Pure ASCII does not use the default char; the flag is optional
        def = true;
        T(cCodePage::fromUtf16(cCodePage::CP1252, w, 1, out, 8, '?', false,
                               &def) == 1);
        T(!def);
        T(cCodePage::fromUtf16(cCodePage::CP1252, w, 2, out, 8) == 2);
        // Truncation reports the full size
        def = false;
        T(cCodePage::fromUtf16(cCodePage::CP1252, w, 7, out, 2, '?', false,
                               &def) == 6);
        T((out[0] == 'a') && (out[1] == '?'));
        // Unsupported page
        T(!cCodePage::isSupported(99999) && cCodePage::isSupported(437));
        bool threw = false;
        try { cCodePage::getTable((cCodePage::Id)99999); }
        catch (cException&) { threw = true; }
        T(threw);
    }

    void test_codepage_tables()
    {
        // FNV-1a over each UTF-16 mapping, from CPython codec tables with
        // the documented Windows undefined-byte policy.
        struct Expected { uint id; uint32 hash; };
        const Expected pages[] = {
            { 437, 0x4D308040u },
            { 720, 0xCB54144Cu },
            { 737, 0x3AD06BC2u },
            { 775, 0xA4ACA300u },
            { 850, 0xC42996D0u },
            { 852, 0x4D591DEBu },
            { 855, 0x7E679CD6u },
            { 856, 0x75AFF4A5u },
            { 857, 0x7D837704u },
            { 858, 0x51D6417Bu },
            { 860, 0x290581F3u },
            { 861, 0x6EE79FB7u },
            { 862, 0xA291C04Eu },
            { 863, 0x2D304D6Fu },
            { 864, 0x651B0DD4u },
            { 865, 0xD7091008u },
            { 866, 0xC94F511Du },
            { 869, 0x8C3FB9CBu },
            { 874, 0x751240D1u },
            { 1250, 0x46C01BA5u },
            { 1251, 0x865AEB5Du },
            { 1252, 0x1F0FB4AFu },
            { 1253, 0x3F2FCAEBu },
            { 1254, 0x73AC6D07u },
            { 1256, 0x84F9EA20u },
            { 1257, 0x7D2CD804u },
            { 1258, 0x2B601276u },
            { 10000, 0x270D7788u },
            { 10006, 0x3E938A94u },
            { 10007, 0x0BFEDEE2u },
            { 10029, 0x10C769FCu },
            { 10079, 0x230E8E81u },
            { 10081, 0x4FBE2D24u },
            { 10082, 0xFBBEFE5Eu },
            { 20866, 0x415E04A9u },
            { 21866, 0xED08E93Au },
            { 28591, 0x90A458C5u },
            { 28592, 0x070D570Eu },
            { 28593, 0xDAEFE744u },
            { 28594, 0xA6FEEF21u },
            { 28595, 0x258D6261u },
            { 28596, 0x98E099F9u },
            { 28597, 0xA1869E7Fu },
            { 28598, 0xF4599334u },
            { 28599, 0x87FFE0CAu },
            { 28600, 0xAB9BC02Eu },
            { 28601, 0x36727131u },
            { 28603, 0xD20E6E4Cu },
            { 28604, 0x4529D464u },
            { 28605, 0x25CB4D27u },
            { 28606, 0xD9E65A4Bu },
        };
        for (uint p = 0; p < sizeof(pages) / sizeof(pages[0]); p++)
        {
            const cCodePage::Id id = (cCodePage::Id)pages[p].id;
            T(cCodePage::isSupported(pages[p].id));
            const char16* table = cCodePage::getTable(id);
            uint32 hash = 2166136261u;
            for (uint b = 0; b < 256; b++)
            {
                const uint8 byte = (uint8)b;
                char16 decoded = 0;
                T(cCodePage::toUtf16(id, &byte, 1, &decoded, 1) == 1);
                T(decoded == table[b]);
                hash = (hash ^ decoded) * 16777619u;
                if (decoded != 0xFFFD)
                {
                    uint8 encoded = 0;
                    bool used = true;
                    T(cCodePage::fromUtf16(id, &decoded, 1, &encoded, 1,
                                           '?', false, &used) == 1);
                    T(!used && table[encoded] == decoded);
                }
            }
            T(hash == pages[p].hash);
        }
        T(cCodePage::getTable(cCodePage::CP1251)[0xC0] == 0x0410);
        T(cCodePage::getTable(cCodePage::CP1256)[0xC7] == 0x0627);
        T(cCodePage::getTable(cCodePage::CP874)[0xA1] == 0x0E01);
        T(cCodePage::getTable(cCodePage::CP864)[0x25] == 0x066A);
    }

    void test_bestFit()
    {
        // U+0100 (A with macron) and U+0161 (in 1252 directly) and U+2013
        const char16 w[] = { 0x0100, 0x0161, 0x2014, 0x2002, 0xFF21, 0x4E2D,
                             0x00C0 };
        uint8 out[8];
        bool def = true;
        T(cCodePage::fromUtf16(cCodePage::CP1252, w, 7, out, 8, '?', true,
                               &def) == 7);
        T(def);     // only U+4E2D
        T(out[0] == 'A');
        T(out[1] == 0x9A);      // direct
        T(out[2] == 0x97);      // em dash is in the page: direct, not '-'
        T(out[3] == ' ');
        T(out[4] == 'A');       // full-width A
        T(out[5] == '?');
        T(out[6] == 0xC0);      // direct
        // Without best fit those are defaults
        def = false;
        T(cCodePage::fromUtf16(cCodePage::CP1252, w, 1, out, 8, '?', false,
                               &def) == 1);
        T(def && (out[0] == '?'));
        // Only best fit characters: the flag stays clear
        const char16 only[] = { 0x0107, 0x2212 };
        def = true;
        T(cCodePage::fromUtf16(cCodePage::CP1252, only, 2, out, 8, '?', true,
                               &def) == 2);
        T(!def && (out[0] == 'c') && (out[1] == '-'));
        // CP437: U+00C0 is not in the page, the base letter is
        const char16 g[] = { 0x00C0, 0x0160, 0x0178 };
        T(cCodePage::fromUtf16(cCodePage::CP437, g, 3, out, 8, '?', true,
                               &def) == 3);
        T(!def && (out[0] == 'A') && (out[1] == 'S') && (out[2] == 'Y'));
    }

    virtual void test()
    {
        test_string16();
        test_utf8_valid();
        test_utf8_invalid();
        test_utf8_buffers();
        test_utf16_to_utf8();
        test_cp1252();
        test_cp1255();
        test_cp437();
        test_codepage_tables();
        test_fromUtf16_default();
        test_bestFit();
    }

    virtual cString getName() { return __FILE__; }
};

cTestUtf16 g_globalTestUtf16;
