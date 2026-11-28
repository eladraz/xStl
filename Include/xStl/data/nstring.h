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

#ifndef __TBA_STL_NSTRING_H
#define __TBA_STL_NSTRING_H

/**
 * @addtogroup xstl_data_strings
 * @{
 */

/**
 * @file nstring.h
 * @brief The narrow, byte-exact string of xStl.
 *
 * @details cNString is a string of `char`, independent of `XSTL_UNICODE`. It
 *    keeps its length, may contain any byte (including NUL), and is always
 *    NUL-terminated. It has the member names of cString and replaces
 *    the C++ standard `string`. Strings up to 15 bytes live inside the object (32 bytes on
 *    a 64 bit target); longer strings live on the heap.
 *
 * Differences from cString (all deliberate, byte-exact behaviour):
 * - `<`, `<=`, `>`, `>=` and compare() are byte comparisons (unsigned bytes,
 *   then length); cString's `<` ignores the case. icompare() folds A-Z only.
 * - find()/rfind() return MAX_UINT when nothing is found (cString returns
 *   length()). An empty needle is found at min(start, length()), as
 *   the C++ standard `string` does; find() with start > length() fails.
 * - replace() is a single left-to-right pass over the original text, so the
 *   replacement may contain the searched text; an empty search is a no-op.
 * - split() returns the pieces between the divider occurrences, so a leading
 *   divider yields an empty first piece; an empty divider yields one piece.
 * - pad() honours its padding character.
 * - Appending a NUL byte is allowed.
 * - find()/rfind()/findLastOf() return MAX_UINT, which is 64 bit on LP64
 *   targets: never store a position in a uint32 or an int.
 * - toString() goes through cString(const char*), so it stops at the first
 *   embedded NUL.
 * - Lengths are limited to 4 GiB - 2: every operation that would exceed it
 *   throws cException(EXCEPTION_OUT_OF_RANGE) before changing the string.
 * - A NULL `const char*` compares as an empty string.
 * - compare() and the operators treat bytes as unsigned.
 * Out of range positions behave as in cString: mid(), part(), left(), right(),
 * insert() and remove() clamp; operator[] asserts `0 <= index <= length()`
 * (debug builds), where `[length()]` is the terminating NUL.
 *
 * @author Elad Raz
 */

#if !(defined(__cplusplus) && (__cplusplus >= 201103L)) && \
    !(defined(_MSC_VER) && (_MSC_VER >= 1900))
    #error "xStl/data/nstring.h requires C++11 (rvalue references)"
#endif

#include "xStl/types.h"
#include "xStl/operators.h"
#include "xStl/data/list.h"
#include "xStl/data/string.h"

#if defined(__GNUC__) || defined(__clang__)
    #ifndef XSTL_PRINTF_FORMAT
        /** @brief printf-style format checking of the arguments. */
        #define XSTL_PRINTF_FORMAT(fmtIndex, firstArg) \
            __attribute__((format(printf, fmtIndex, firstArg)))
    #endif
#else
    #ifndef XSTL_PRINTF_FORMAT
        #define XSTL_PRINTF_FORMAT(fmtIndex, firstArg)
    #endif
#endif

/**
 * @brief The narrow byte-exact string.
 */
class cNString
{
public:
    /** @brief The result of a comparison, same values as cString. */
    enum CompareType {
        LowerThan   = -1,
        EqualTo     = 0,
        GreaterThan = 1
    };

    /** @brief Number of bytes (without the NUL) stored inside the object. */
    enum { InlineCapacity = 15 };

    /** @brief Empty string. */
    cNString();
    /** @brief Copy a NUL-terminated string. NULL gives an empty string. */
    cNString(const char* s);
    /** @brief Copy exactly @a length bytes, which may contain NUL. */
    cNString(const char* s, uint length);
    /** @brief A one byte string (the byte may be NUL). */
    explicit cNString(char ch);
    /**
     * @brief The bytes of a cString, with the same mapping as
     *    cString::getASCIIstring() (stops at the first NUL). Same as fromString().
     */
    explicit cNString(const cString& s);
    /**
     * @brief The text of a number: base 10 is "%d"/"%u"/"%lld"/"%llu", other
     *    bases (2..47) use the alphabet of cString, "-" for negative values.
     */
    /** Every fundamental integer type has its own constructor, so size_t,
     *  long, DWORD, int and the literal 0 resolve on every platform. A plain
     *  `char` is a character, `signed char` and `unsigned char` are numbers. */
    explicit cNString(signed char n, uint base = 10) { initSigned((int64)n, base); }
    explicit cNString(unsigned char n, uint base = 10) { initUnsigned((uint64)n, base); }
    explicit cNString(short n, uint base = 10) { initSigned((int64)n, base); }
    explicit cNString(unsigned short n, uint base = 10) { initUnsigned((uint64)n, base); }
    explicit cNString(int n, uint base = 10) { initSigned((int64)n, base); }
    explicit cNString(unsigned int n, uint base = 10) { initUnsigned((uint64)n, base); }
    explicit cNString(long n, uint base = 10) { initSigned((int64)n, base); }
    explicit cNString(unsigned long n, uint base = 10) { initUnsigned((uint64)n, base); }
    explicit cNString(long long n, uint base = 10) { initSigned((int64)n, base); }
    explicit cNString(unsigned long long n, uint base = 10) { initUnsigned((uint64)n, base); }

    cNString(const cNString& other);
    /** @brief Move: @a other is left empty and valid. */
    cNString(cNString&& other);
    ~cNString();
    cNString& operator = (const cNString& other);
    cNString& operator = (cNString&& other);
    cNString& operator = (const char* other);

    /** @brief Number of bytes. */
    uint length() const { return (uint)m_len; }
    bool isEmpty() const { return m_len == 0; }
    /** @brief The bytes, always NUL-terminated (also at [length()]). */
    const char* getBuffer() const { return m_data; }
    /**
     * @brief Writable bytes. The length does not change by writing; use
     *    changeLength() after reserve() to grow.
     */
    char* getBuffer() { return m_data; }

    /** @brief Make room for @a capacity bytes (without the NUL). */
    void reserve(uint capacity);
    /** @brief Make the string empty (the memory is kept). */
    void clear();
    /** @brief Truncate or extend with @a fill bytes to exactly @a length. */
    void changeLength(uint length, char fill = 0);

    cNString mid(uint index, int size) const;
    cNString part(uint index1, uint index2) const;
    cNString left(int size) const;
    cNString right(int size) const;

    void concat(const cNString& other);
    /** @brief Append @a length bytes (may contain NUL). */
    cNString& appendBytes(const char* p, uint length);
    /** @brief Insert at @a index (clamped to length()). */
    cNString& insert(uint index, const cNString& other);
    /** @brief Erase up to @a count bytes at @a index. */
    cNString& remove(uint index, uint count);

    CompareType compare(const char* other) const;
    CompareType compare(const cNString& other) const;
    CompareType icompare(const char* other) const;
    CompareType icompare(const cNString& other) const;

    /** @brief Position of the first match at or after @a start, or MAX_UINT. */
    uint find(const cNString& needle, uint start = 0) const;
    uint find(char ch, uint start = 0) const;
    /** @brief Position of the last match starting at or before @a start. */
    uint rfind(const cNString& needle, uint start = MAX_UINT) const;
    uint rfind(char ch, uint start = MAX_UINT) const;
    /** @brief Last position at or before @a start holding one of @a chars. */
    uint findLastOf(const char* chars, uint start = MAX_UINT) const;

    cNString& replace(const cNString& findString, const cNString& replaceString);
    /** @brief Remove leading and trailing ' ' and '\\t'. */
    cNString& trim();
    /** @brief ASCII only. */
    cNString& makeUpper();
    cNString& makeLower();
    cList<cNString> split(const cNString& divider) const;

    static cNString dup(const cNString& object, uint number);
    static cNString dup(char ch, uint number);
    static cNString pad(const cNString& object, uint number, char padding = ' ');

    /** @brief vsnprintf into the end of the string. */
    cNString& appendFormat(const char* fmt, ...) XSTL_PRINTF_FORMAT(2, 3);
    static cNString format(const char* fmt, ...) XSTL_PRINTF_FORMAT(1, 2);

    /** @brief The same mapping as cString::getASCIIstring(). */
    static cNString fromString(const cString& s);
    /** @brief The same mapping as cString(const char*). */
    cString toString() const;

    bool operator == (const cNString& other) const;
    bool operator < (const cNString& other) const;
    MAKE_SIMPLE_OPERATORS(cNString);

    cNString& operator += (const cNString& other);
    cNString& operator += (const char* other);
    cNString& operator += (char ch);
    cNString operator + (const cNString& other) const;
    cNString operator + (const char* other) const;
    cNString operator + (char ch) const;

    cNString& operator << (const cNString& other) { concat(other); return *this; }
    cNString& operator << (const char* other) { return *this += other; }
    cNString& operator << (char ch) { return *this += ch; }
    cNString& operator << (signed char n) { concat(cNString(n)); return *this; }
    cNString& operator << (unsigned char n) { concat(cNString(n)); return *this; }
    cNString& operator << (short n) { concat(cNString(n)); return *this; }
    cNString& operator << (unsigned short n) { concat(cNString(n)); return *this; }
    cNString& operator << (int n) { concat(cNString(n)); return *this; }
    cNString& operator << (unsigned int n) { concat(cNString(n)); return *this; }
    cNString& operator << (long n) { concat(cNString(n)); return *this; }
    cNString& operator << (unsigned long n) { concat(cNString(n)); return *this; }
    cNString& operator << (long long n) { concat(cNString(n)); return *this; }
    cNString& operator << (unsigned long long n) { concat(cNString(n)); return *this; }

    char& operator [] (int index);
    char operator [] (int index) const;

private:
    void init();
    void release();
    void grow(uint64 needed);
    void initSigned(int64 n, uint base);
    void initUnsigned(uint64 n, uint base);
    void assignNumber(uint64 magnitude, bool negative, uint base);

    char* m_data;
    // 32 bit on purpose: uint is 64 bit on LP64 targets and the object must
    // stay 32 bytes. Strings are limited to 4 GiB - 2 bytes.
    uint32 m_len;
    uint32 m_cap;                        // bytes available without the NUL
    char  m_inline[InlineCapacity + 1];
};

/** @brief Concatenate a C string and a cNString. */
cNString operator + (const char* left, const cNString& right);
/** @brief Comparison with a C string on the left. */
bool operator == (const char* left, const cNString& right);
bool operator != (const char* left, const cNString& right);
/** @brief Concatenate a byte and a cNString. */
cNString operator + (char left, const cNString& right);

/**
 * @brief Hash function of cHash: FNV-1a 64 over the bytes, folded
 *    (h ^= h >> 32) and reduced modulo @a range.
 */
uint cHashFunction(const cNString& index, uint range);

/** @} */
#endif // __TBA_STL_NSTRING_H
