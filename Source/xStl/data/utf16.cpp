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


#include "xStl/xStlPrecompiled.h"
/*
 * utf16.cpp
 *
 * Implementation file.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/data/utf16.h"

namespace {

/// Sink of code units which counts everything and stores what fits.
template <class T>
struct Sink
{
    Sink(T* p, uint cap) : m_p(p), m_cap(cap), m_need(0) {}

    /// Add a code point made of 'n' units (u[0..n-1]), written all or none.
    void put(const T* u, uint n)
    {
        if ((m_p != NULL) && (m_need + n <= m_cap))
            for (uint i = 0; i < n; i++)
                m_p[m_need + i] = u[i];
        m_need += n;
    }

    T* m_p;
    uint m_cap;
    uint m_need;
};

void putUtf16(Sink<char16>& out, uint32 cp)
{
    char16 u[2];
    if (cp < 0x10000)
    {
        u[0] = (char16)cp;
        out.put(u, 1);
    } else
    {
        cp -= 0x10000;
        u[0] = (char16)(0xD800 + (cp >> 10));
        u[1] = (char16)(0xDC00 + (cp & 0x3FF));
        out.put(u, 2);
    }
}

void putUtf8(Sink<uint8>& out, uint32 cp)
{
    uint8 b[4];
    if (cp < 0x80)
    {
        b[0] = (uint8)cp;
        out.put(b, 1);
    } else if (cp < 0x800)
    {
        b[0] = (uint8)(0xC0 | (cp >> 6));
        b[1] = (uint8)(0x80 | (cp & 0x3F));
        out.put(b, 2);
    } else if (cp < 0x10000)
    {
        b[0] = (uint8)(0xE0 | (cp >> 12));
        b[1] = (uint8)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (uint8)(0x80 | (cp & 0x3F));
        out.put(b, 3);
    } else
    {
        b[0] = (uint8)(0xF0 | (cp >> 18));
        b[1] = (uint8)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (uint8)(0x80 | ((cp >> 6) & 0x3F));
        b[3] = (uint8)(0x80 | (cp & 0x3F));
        out.put(b, 4);
    }
}

#ifdef XSTL_UNICODE
// wchar_t holds UTF-16 units on Windows and Unicode scalars on Unix.
uint encodeNative(const character* src, uint length, uint8* dst, uint capacity)
{
    Sink<uint8> out(dst, capacity);
    for (uint i = 0; i < length; ++i)
    {
        uint32 cp = (uint32)src[i];
        if (sizeof(character) == 2 && cp >= 0xD800 && cp <= 0xDBFF &&
            i + 1 < length && src[i+1] >= 0xDC00 && src[i+1] <= 0xDFFF)
            cp = 0x10000 + ((cp - 0xD800) << 10) + (src[++i] - 0xDC00);
        else if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            cp = 0xFFFD;
        if (out.m_need > MAX_UINT32 - 5)
        {
            const uint width = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
            if (out.m_need >= MAX_UINT32 - width)
                XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
        }
        putUtf8(out, cp);
    }
    return out.m_need;
}
#endif

} // anonymous namespace

cNString cUtf16::toUtf8(const cString& text)
{
    const character* src = text.getBuffer();
    const uint length = text.length();
#ifdef XSTL_UNICODE
    cNString result;
    const uint bytes = encodeNative(src, length, NULL, 0);
    result.changeLength(bytes);
    if (bytes == length)
    {
        // ASCII needs no further decoding.
        for (uint i = 0; i < length; ++i)
            result.getBuffer()[i] = (char)src[i];
    }
    else
        encodeNative(src, length, (uint8*)result.getBuffer(), bytes);
    return result;
#else
    return cNString(src, length);
#endif
}

uint cUtf16::utf8ToUtf16(const uint8* src, uint srcLength,
                         char16* dst, uint dstCapacity, bool* invalid)
{
    Sink<char16> out(dst, dstCapacity);
    bool bad = false;
    uint i = 0;
    while (i < srcLength)
    {
        uint8 lead = src[i++];
        if (lead < 0x80)
        {
            char16 u = lead;
            out.put(&u, 1);
            continue;
        }

        // Lead byte: number of continuation bytes and the legal range of the
        // first continuation byte (rejects overlong forms, surrogates and
        // values above U+10FFFF)
        uint need;
        uint32 cp;
        uint8 lo = 0x80, hi = 0xBF;
        if ((lead >= 0xC2) && (lead <= 0xDF))
        {
            need = 1; cp = lead & 0x1F;
        } else if ((lead >= 0xE0) && (lead <= 0xEF))
        {
            need = 2; cp = lead & 0x0F;
            if (lead == 0xE0) lo = 0xA0;
            if (lead == 0xED) hi = 0x9F;
        } else if ((lead >= 0xF0) && (lead <= 0xF4))
        {
            need = 3; cp = lead & 0x07;
            if (lead == 0xF0) lo = 0x90;
            if (lead == 0xF4) hi = 0x8F;
        } else
        {
            // 0x80-0xC1 and 0xF5-0xFF never start a sequence
            bad = true;
            putUtf16(out, 0xFFFD);
            continue;
        }

        bool ok = true;
        for (uint k = 0; k < need; k++)
        {
            if ((i >= srcLength) || (src[i] < lo) || (src[i] > hi))
            {
                // Truncated or broken: one U+FFFD for the maximal valid
                // prefix; the offending byte is processed again
                ok = false;
                break;
            }
            cp = (cp << 6) | (src[i] & 0x3F);
            i++;
            lo = 0x80;
            hi = 0xBF;
        }
        if (!ok)
        {
            bad = true;
            putUtf16(out, 0xFFFD);
        } else
        {
            putUtf16(out, cp);
        }
    }
    if (invalid != NULL)
        *invalid = bad;
    return out.m_need;
}

uint cUtf16::utf16ToUtf8(const char16* src, uint srcLength,
                         uint8* dst, uint dstCapacity, bool* invalid)
{
    Sink<uint8> out(dst, dstCapacity);
    bool bad = false;
    uint i = 0;
    while (i < srcLength)
    {
        uint32 u = src[i++];
        if ((u >= 0xD800) && (u <= 0xDBFF) && (i < srcLength) &&
            (src[i] >= 0xDC00) && (src[i] <= 0xDFFF))
        {
            u = 0x10000 + ((u - 0xD800) << 10) + (src[i] - 0xDC00);
            i++;
        } else if ((u >= 0xD800) && (u <= 0xDFFF))
        {
            bad = true;
            u = 0xFFFD;
        }
        putUtf8(out, u);
    }
    if (invalid != NULL)
        *invalid = bad;
    return out.m_need;
}

uint cUtf16::length(const char16* str)
{
    if (str == NULL)
        return 0;
    uint n = 0;
    while (str[n] != 0)
        n++;
    return n;
}

cString16::cString16()
{
    m_units.append(0);
}

cString16::cString16(const char16* str)
{
    m_units.append(0);
    append(str, cUtf16::length(str));
}

cString16::cString16(const char16* str, uint length)
{
    m_units.append(0);
    append(str, length);
}

uint cString16::length() const
{
    return m_units.getSize() - 1;
}

bool cString16::isEmpty() const
{
    return length() == 0;
}

const char16* cString16::getBuffer() const
{
    return m_units.getBuffer();
}

char16 cString16::operator [] (uint index) const
{
    if (index >= length())
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    return m_units[index];
}

void cString16::clear()
{
    m_units.changeSize(1);
    m_units[0] = 0;
}

void cString16::append(char16 unit)
{
    uint n = length();
    m_units.changeSize(n + 2);
    m_units[n] = unit;
    m_units[n + 1] = 0;
}

void cString16::append(const char16* str, uint len)
{
    if ((str == NULL) || (len == 0))
        return;
    const uint n = length();
    if (len > MAX_UINT - n - 1)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
    // Keep an offset across reallocation. Copy backwards for slices that
    // include the old terminator, which can overlap the destination.
    const char16* begin = m_units.getBuffer();
    const bool alias = str >= begin && str <= begin + n;
    const uint offset = alias ? (uint)(str - begin) : 0;
    if (alias && len > n + 1 - offset)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    m_units.changeSize(n + len + 1);
    char16* data = m_units.getBuffer();
    if (alias)
        str = data + offset;
    for (uint i = len; i != 0; --i)
        data[n + i - 1] = str[i - 1];
    m_units[n + len] = 0;
}

void cString16::append(const cString16& other)
{
    append(other.getBuffer(), other.length());
}

void cString16::appendCodePoint(uint32 codePoint)
{
    if ((codePoint > 0x10FFFF) ||
        ((codePoint >= 0xD800) && (codePoint <= 0xDFFF)))
        codePoint = 0xFFFD;
    if (codePoint < 0x10000)
    {
        append((char16)codePoint);
    } else
    {
        codePoint -= 0x10000;
        append((char16)(0xD800 + (codePoint >> 10)));
        append((char16)(0xDC00 + (codePoint & 0x3FF)));
    }
}

bool cString16::operator == (const cString16& other) const
{
    if (length() != other.length())
        return false;
    for (uint i = 0; i < length(); i++)
        if (m_units[i] != other.m_units[i])
            return false;
    return true;
}

bool cString16::operator != (const cString16& other) const
{
    return !(*this == other);
}

cString16 cString16::fromUtf8(const char* utf8, uint len, bool* invalid)
{
    cString16 result;
    if ((utf8 == NULL) || (len == 0))
    {
        if (invalid != NULL)
            *invalid = false;
        return result;
    }
    const uint8* src = (const uint8*)utf8;
    uint need = cUtf16::utf8ToUtf16(src, len, NULL, 0, invalid);
    result.m_units.changeSize(need + 1);
    cUtf16::utf8ToUtf16(src, len, result.m_units.getBuffer(), need, NULL);
    result.m_units[need] = 0;
    return result;
}

cString16 cString16::fromUtf8(const cNString& utf8, bool* invalid)
{
    return fromUtf8(utf8.getBuffer(), utf8.length(), invalid);
}

cNString cString16::toUtf8(bool* invalid) const
{
    cNString result;
    uint n = length();
    if (n == 0)
    {
        if (invalid != NULL)
            *invalid = false;
        return result;
    }
    uint need = cUtf16::utf16ToUtf8(m_units.getBuffer(), n, NULL, 0, invalid);
    result.changeLength(need);
    cUtf16::utf16ToUtf8(m_units.getBuffer(), n,
                        (uint8*)result.getBuffer(), need, NULL);
    return result;
}
