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
 * nstring.cpp
 *
 * Implementation file.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/except/assert.h"
#include "xStl/except/exception.h"
#include "xStl/data/string.h"
#include "xStl/data/hash.h"
#include "xStl/data/nstring.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

// The alphabet of cString for the bases 2..47
static const char g_baseStrip[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()-+";

static cNString::CompareType order(const char* a, uint aLen,
                                   const char* b, uint bLen)
{
    uint n = (aLen < bLen) ? aLen : bLen;
    int r = (n == 0) ? 0 : memcmp(a, b, n);
    if (r < 0) return cNString::LowerThan;
    if (r > 0) return cNString::GreaterThan;
    if (aLen < bLen) return cNString::LowerThan;
    if (aLen > bLen) return cNString::GreaterThan;
    return cNString::EqualTo;
}

// Throws (before anything is changed) when a length would reach MAX_UINT32,
// which is the limit of the 32 bit length and capacity members.
static inline void checkLength(uint64 total)
{
    if (total >= (uint64)MAX_UINT32)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
}

static inline unsigned char foldByte(char c)
{
    unsigned char u = (unsigned char)c;
    return (u >= 'A' && u <= 'Z') ? (unsigned char)(u - 'A' + 'a') : u;
}

static inline bool isBlankByte(char c)
{
    return c == ' ' || c == '\t';
}

void cNString::init()
{
    m_data = m_inline;
    m_len = 0;
    m_cap = InlineCapacity;
    m_inline[0] = '\0';
}

void cNString::release()
{
    if (m_data != m_inline)
    {
        delete[] m_data;
    }
    init();
}

void cNString::grow(uint64 needed)
{
    checkLength(needed);
    if (needed <= m_cap)
        return;
    uint64 newCap = (uint64)m_cap * 2;
    if (newCap < needed)
        newCap = needed;
    if (newCap >= MAX_UINT32)
        newCap = MAX_UINT32 - 1;
    char* p = new char[(size_t)newCap + 1];
    memcpy(p, m_data, (size_t)m_len + 1);
    if (m_data != m_inline)
        delete[] m_data;
    m_data = p;
    m_cap = (uint32)newCap;
}

cNString::cNString()
{
    init();
}

cNString::cNString(const char* s)
{
    init();
    if (s != NULL)
        appendBytes(s, (uint)strlen(s));
}

cNString::cNString(const char* s, uint length)
{
    init();
    appendBytes(s, length);
}

cNString::cNString(char ch)
{
    init();
    appendBytes(&ch, 1);
}

void cNString::assignNumber(uint64 magnitude, bool negative, uint base)
{
    ASSERT_MSG(base >= 2 && base < sizeof(g_baseStrip) - 1,
               XSTL_STRING("cNString: There isn't enough strip for the conversion operation."));
    if (base < 2 || base >= sizeof(g_baseStrip) - 1)
        base = 10;

    char tmp[70];
    uint pos = (uint)sizeof(tmp);
    do
    {
        tmp[--pos] = g_baseStrip[magnitude % base];
        magnitude /= base;
    } while (magnitude != 0);
    if (negative)
        tmp[--pos] = '-';
    appendBytes(tmp + pos, (uint)(sizeof(tmp) - pos));
}

void cNString::initSigned(int64 n, uint base)
{
    init();
    assignNumber(n < 0 ? (uint64)0 - (uint64)n : (uint64)n, n < 0, base);
}

void cNString::initUnsigned(uint64 n, uint base)
{
    init();
    assignNumber(n, false, base);
}

cNString::cNString(const cNString& other)
{
    init();
    appendBytes(other.m_data, other.m_len);
}

cNString::cNString(cNString&& other)
{
    if (other.m_data == other.m_inline)
    {
        init();
        memcpy(m_inline, other.m_inline, sizeof(m_inline));
        m_len = other.m_len;
    } else
    {
        m_data = other.m_data;
        m_len = other.m_len;
        m_cap = other.m_cap;
        m_inline[0] = '\0';
    }
    other.init();
}

cNString::~cNString()
{
    if (m_data != m_inline)
        delete[] m_data;
}

cNString& cNString::operator = (const cNString& other)
{
    if (this != &other)
    {
        m_len = 0;
        m_data[0] = '\0';
        appendBytes(other.m_data, other.m_len);
    }
    return *this;
}

cNString& cNString::operator = (cNString&& other)
{
    if (this != &other)
    {
        if (m_data != m_inline)
            delete[] m_data;
        if (other.m_data == other.m_inline)
        {
            m_data = m_inline;
            m_cap = InlineCapacity;
            memcpy(m_inline, other.m_inline, sizeof(m_inline));
            m_len = other.m_len;
        } else
        {
            m_data = other.m_data;
            m_len = other.m_len;
            m_cap = other.m_cap;
        }
        other.init();
    }
    return *this;
}

cNString& cNString::operator = (const char* other)
{
    // Copy first: other may point into this string
    return *this = cNString(other);
}

void cNString::reserve(uint capacity)
{
    grow(capacity);
}

void cNString::clear()
{
    m_len = 0;
    m_data[0] = '\0';
}

void cNString::changeLength(uint length, char fill)
{
    checkLength(length);
    if (length > m_len)
    {
        grow(length);
        memset(m_data + m_len, (unsigned char)fill, length - m_len);
    }
    m_len = (uint32)length;
    m_data[m_len] = '\0';
}

cNString cNString::mid(uint index, int size) const
{
    if (size <= 0)
        return cNString();
    uint64 end = (uint64)index + (uint64)size;
    return part(index, (end > m_len) ? m_len : (uint)end);
}

cNString cNString::part(uint index1, uint index2) const
{
    if (index1 > index2)
        return cNString();
    if (index1 > m_len) index1 = m_len;
    if (index2 > m_len) index2 = m_len;
    return cNString(m_data + index1, index2 - index1);
}

cNString cNString::left(int size) const
{
    if (size <= 0)
        return cNString();
    if ((uint)size > m_len) size = (int)m_len;
    return cNString(m_data, (uint)size);
}

cNString cNString::right(int size) const
{
    if (size <= 0)
        return cNString();
    if ((uint)size > m_len) size = (int)m_len;
    return cNString(m_data + m_len - size, (uint)size);
}

void cNString::concat(const cNString& other)
{
    appendBytes(other.m_data, other.m_len);
}

cNString& cNString::appendBytes(const char* p, uint length)
{
    if (length == 0)
        return *this;
    ASSERT(p != NULL);
    checkLength((uint64)length + m_len);
    // p may point into this string, which grow() can move
    bool inside = (p >= m_data) && (p <= m_data + m_len);
    size_t offset = inside ? (size_t)(p - m_data) : 0;
    grow((uint64)m_len + length);
    if (inside)
        p = m_data + offset;
    memmove(m_data + m_len, p, length);
    m_len += (uint32)length;
    m_data[m_len] = '\0';
    return *this;
}

cNString& cNString::insert(uint index, const cNString& other)
{
    if (index > m_len) index = m_len;
    if (other.m_len == 0)
        return *this;
    cNString copy(other); // other may be this string
    grow((uint64)m_len + copy.m_len);
    memmove(m_data + index + copy.m_len, m_data + index, (size_t)m_len - index + 1);
    memcpy(m_data + index, copy.m_data, copy.m_len);
    m_len += copy.m_len;
    return *this;
}

cNString& cNString::remove(uint index, uint count)
{
    if (index >= m_len || count == 0)
        return *this;
    if (count > m_len - index) count = m_len - index;
    memmove(m_data + index, m_data + index + count, (size_t)m_len - index - count + 1);
    m_len -= (uint32)count;
    return *this;
}

cNString::CompareType cNString::compare(const char* other) const
{
    if (other == NULL) other = "";
    return order(m_data, m_len, other, (uint)strlen(other));
}

cNString::CompareType cNString::compare(const cNString& other) const
{
    return order(m_data, m_len, other.m_data, other.m_len);
}

cNString::CompareType cNString::icompare(const char* other) const
{
    return icompare(cNString(other));
}

cNString::CompareType cNString::icompare(const cNString& other) const
{
    uint n = (m_len < other.m_len) ? m_len : other.m_len;
    for (uint i = 0; i < n; i++)
    {
        unsigned char a = foldByte(m_data[i]);
        unsigned char b = foldByte(other.m_data[i]);
        if (a != b)
            return (a < b) ? LowerThan : GreaterThan;
    }
    if (m_len < other.m_len) return LowerThan;
    if (m_len > other.m_len) return GreaterThan;
    return EqualTo;
}

uint cNString::find(const cNString& needle, uint start) const
{
    if (start > m_len)
        return MAX_UINT;
    if (needle.m_len == 0)
        return start;
    if (needle.m_len > m_len - start)
        return MAX_UINT;
    uint last = m_len - needle.m_len;
    for (uint i = start; i <= last; i++)
    {
        const void* hit = memchr(m_data + i, (unsigned char)needle.m_data[0], last - i + 1);
        if (hit == NULL)
            return MAX_UINT;
        i = (uint)((const char*)hit - m_data);
        if (memcmp(m_data + i, needle.m_data, needle.m_len) == 0)
            return i;
    }
    return MAX_UINT;
}

uint cNString::find(char ch, uint start) const
{
    if (start >= m_len)
        return MAX_UINT;
    const void* hit = memchr(m_data + start, (unsigned char)ch, m_len - start);
    return (hit == NULL) ? MAX_UINT : (uint)((const char*)hit - m_data);
}

uint cNString::rfind(const cNString& needle, uint start) const
{
    if (needle.m_len > m_len)
        return MAX_UINT;
    uint i = m_len - needle.m_len;
    if (start < i) i = start;
    if (needle.m_len == 0)
        return i;
    for (;;)
    {
        if (m_data[i] == needle.m_data[0] &&
            memcmp(m_data + i, needle.m_data, needle.m_len) == 0)
            return i;
        if (i == 0)
            return MAX_UINT;
        i--;
    }
}

uint cNString::rfind(char ch, uint start) const
{
    if (m_len == 0)
        return MAX_UINT;
    uint i = m_len - 1;
    if (start < i) i = start;
    for (;;)
    {
        if (m_data[i] == ch)
            return i;
        if (i == 0)
            return MAX_UINT;
        i--;
    }
}

uint cNString::findLastOf(const char* chars, uint start) const
{
    if (chars == NULL || m_len == 0)
        return MAX_UINT;
    size_t n = strlen(chars);
    uint i = m_len - 1;
    if (start < i) i = start;
    for (;;)
    {
        if (n != 0 && memchr(chars, (unsigned char)m_data[i], n) != NULL)
            return i;
        if (i == 0)
            return MAX_UINT;
        i--;
    }
}

cNString& cNString::replace(const cNString& findString,
                            const cNString& replaceString)
{
    if (findString.m_len == 0)
        return *this;
    uint pos = find(findString);
    if (pos == MAX_UINT)
        return *this;

    cNString ret;
    uint from = 0;
    while (pos != MAX_UINT)
    {
        ret.appendBytes(m_data + from, pos - from);
        ret.appendBytes(replaceString.m_data, replaceString.m_len);
        from = pos + findString.m_len;
        pos = find(findString, from);
    }
    ret.appendBytes(m_data + from, m_len - from);
    return *this = static_cast<cNString&&>(ret);
}

cNString& cNString::trim()
{
    uint begin = 0;
    uint end = m_len;
    while (begin < end && isBlankByte(m_data[begin])) begin++;
    while (end > begin && isBlankByte(m_data[end - 1])) end--;
    if (begin > 0)
        memmove(m_data, m_data + begin, end - begin);
    m_len = (uint32)(end - begin);
    m_data[m_len] = '\0';
    return *this;
}

cNString& cNString::makeUpper()
{
    for (uint i = 0; i < m_len; i++)
    {
        if (m_data[i] >= 'a' && m_data[i] <= 'z')
            m_data[i] = (char)(m_data[i] - 'a' + 'A');
    }
    return *this;
}

cNString& cNString::makeLower()
{
    for (uint i = 0; i < m_len; i++)
    {
        if (m_data[i] >= 'A' && m_data[i] <= 'Z')
            m_data[i] = (char)(m_data[i] - 'A' + 'a');
    }
    return *this;
}

cList<cNString> cNString::split(const cNString& divider) const
{
    cList<cNString> ret;
    uint from = 0;
    if (divider.m_len != 0)
    {
        uint pos;
        while ((pos = find(divider, from)) != MAX_UINT)
        {
            ret.append(part(from, pos));
            from = pos + divider.m_len;
        }
    }
    ret.append(part(from, m_len));
    return ret;
}

cNString cNString::dup(const cNString& object, uint number)
{
    cNString ret;
    if (object.m_len != 0)
        checkLength(number);  // number >= MAX_UINT32 can never fit
    checkLength((uint64)object.m_len * number);
    ret.grow((uint64)object.m_len * number);
    for (uint i = 0; i < number; i++)
        ret.concat(object);
    return ret;
}

cNString cNString::dup(char ch, uint number)
{
    cNString ret;
    ret.changeLength(number, ch);
    return ret;
}

cNString cNString::pad(const cNString& object, uint number, char padding)
{
    if (object.m_len >= number)
        return object;
    cNString ret(object);
    ret.changeLength(number, padding);
    return ret;
}

// Formats into a new string, so that arguments pointing into the destination
// stay valid while it grows.
static cNString vformat(const char* fmt, va_list args)
{
    char stackBuf[512];
    cNString ret;
    va_list again;
    va_copy(again, args);
    int n = vsnprintf(stackBuf, sizeof(stackBuf), fmt, args);
    if (n >= 0)
    {
        if ((size_t)n < sizeof(stackBuf))
        {
            ret.appendBytes(stackBuf, (uint)n);
        } else
        {
            checkLength((uint64)n);
            ret.changeLength((uint)n);
            vsnprintf(ret.getBuffer(), (size_t)n + 1, fmt, again);
        }
    }
    va_end(again);
    return ret;
}

cNString& cNString::appendFormat(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    cNString text = vformat(fmt, args);
    va_end(args);
    return appendBytes(text.getBuffer(), text.length());
}

cNString cNString::format(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    cNString ret = vformat(fmt, args);
    va_end(args);
    return ret;
}

cNString::cNString(const cString& s)
{
    init();
    cSArray<char> ascii = s.getASCIIstring();
    const char* bytes = ascii.getBuffer();
    if (bytes != NULL)
        appendBytes(bytes, (uint)strlen(bytes));
}

cNString cNString::fromString(const cString& s)
{
    return cNString(s);
}

cString cNString::toString() const
{
    return cString(getBuffer());
}

bool cNString::operator == (const cNString& other) const
{
    return m_len == other.m_len &&
           (m_len == 0 || memcmp(m_data, other.m_data, m_len) == 0);
}

bool cNString::operator < (const cNString& other) const
{
    return compare(other) == LowerThan;
}

cNString& cNString::operator += (const cNString& other)
{
    concat(other);
    return *this;
}

cNString& cNString::operator += (const char* other)
{
    if (other != NULL)
        appendBytes(other, (uint)strlen(other));
    return *this;
}

cNString& cNString::operator += (char ch)
{
    return appendBytes(&ch, 1);
}

cNString cNString::operator + (const cNString& other) const
{
    cNString ret;
    ret.grow((uint64)m_len + other.m_len);
    ret.appendBytes(m_data, m_len);
    ret.appendBytes(other.m_data, other.m_len);
    return ret;
}

cNString cNString::operator + (const char* other) const
{
    return *this + cNString(other);
}

cNString cNString::operator + (char ch) const
{
    cNString ret(*this);
    ret += ch;
    return ret;
}

char& cNString::operator [] (int index)
{
    ASSERT(index >= 0);
    ASSERT(index <= (int)m_len);
    return m_data[index];
}

char cNString::operator [] (int index) const
{
    ASSERT(index >= 0);
    ASSERT(index <= (int)m_len);
    return m_data[index];
}

bool operator == (const char* left, const cNString& right)
{
    return right == left;
}

bool operator != (const char* left, const cNString& right)
{
    return !(right == left);
}

cNString operator + (const char* left, const cNString& right)
{
    return cNString(left) + right;
}

cNString operator + (char left, const cNString& right)
{
    return cNString(left) + right;
}

uint cHashFunction(const cNString& index, uint range)
{
    // FNV-1a over the bytes, folded to 32 bits
    uint64 h = 14695981039346656037ull;
    const unsigned char* p = (const unsigned char*)index.getBuffer();
    for (uint i = 0; i < index.length(); i++)
    {
        h ^= p[i];
        h *= 1099511628211ull;
    }
    h ^= h >> 32;
    return (uint)(h % range);
}
