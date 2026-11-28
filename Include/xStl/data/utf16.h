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


#ifndef __TBA_STL_UTF16_H
#define __TBA_STL_UTF16_H

/**
 * @addtogroup xstl_data_strings
 * @{
 */

/**
 * @file utf16.h
 * @brief UTF-16 string type and UTF-16 / UTF-8 conversions.
 *
 * @details The type does not depend on the size of wchar_t (4 bytes on
 *    Linux): a character is always a 16 bit code unit (char16), as in Win32
 *    "W" APIs and in PE resources. The converters never throw on bad input:
 *    an invalid UTF-8 sequence or an unpaired UTF-16 surrogate becomes
 *    U+FFFD (the decoders follow the WHATWG "maximal subpart" rule: one
 *    U+FFFD per invalid subpart; overlong forms, encoded surrogates and
 *    values above U+10FFFF are invalid).
 *
 *    All the buffer converters have the same calling convention as the Win32
 *    MultiByteToWideChar / WideCharToMultiByte: they return the number of
 *    output units the whole input needs, and they write to 'dst' only whole
 *    code points that fit into 'dstCapacity'. With dst == NULL they only
 *    count. The caller detects truncation by (result > dstCapacity).
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/data/array.h"
#include "xStl/data/nstring.h"

/** @brief A UTF-16 code unit. */
typedef uint16 char16;

/** @brief The Unicode replacement character. */
#define XSTL_UNICODE_REPLACEMENT ((char16)0xFFFD)

/**
 * @brief Static UTF-16 / UTF-8 conversion functions.
 */
class cUtf16
{
public:
    /**
     * @brief Decode UTF-8 into UTF-16.
     *
     * @param src The UTF-8 bytes (not necessarily NUL-terminated).
     * @param srcLength The number of bytes.
     * @param dst The output buffer or NULL to count only.
     * @param dstCapacity The capacity of dst in char16 units.
     * @param invalid If not NULL, set to true when an invalid sequence was
     *    replaced by U+FFFD (set to false otherwise).
     * @return The number of char16 units the whole input converts to.
     */
    static uint utf8ToUtf16(const uint8* src, uint srcLength,
                            char16* dst, uint dstCapacity,
                            bool* invalid = NULL);

    /**
     * @brief Encode UTF-16 into UTF-8. An unpaired surrogate is encoded as
     *    U+FFFD (EF BF BD).
     *
     * @param src The UTF-16 units.
     * @param srcLength The number of units.
     * @param dst The output buffer or NULL to count only.
     * @param dstCapacity The capacity of dst in bytes.
     * @param invalid If not NULL, set to true when a lone surrogate was
     *    replaced (set to false otherwise).
     * @return The number of bytes the whole input converts to.
     */
    static uint utf16ToUtf8(const char16* src, uint srcLength,
                            uint8* dst, uint dstCapacity,
                            bool* invalid = NULL);

    /**
     * @brief Return the number of units of a NUL-terminated UTF-16 string.
     */
    static uint length(const char16* str);
};

/**
 * @brief An owning UTF-16 string. The buffer is always NUL-terminated (the
 *    NUL is not counted by length()). Embedded NULs are allowed.
 */
class cString16
{
public:
    /** @brief Construct an empty string. */
    cString16();
    /** @brief Copy a NUL-terminated UTF-16 string (NULL is the empty string). */
    cString16(const char16* str);
    /** @brief Copy 'length' units. */
    cString16(const char16* str, uint length);

    /** @brief The number of char16 units (not code points). */
    uint length() const;
    /** @return True when length() == 0. */
    bool isEmpty() const;
    /** @brief The NUL-terminated buffer. Valid until the string changes. */
    const char16* getBuffer() const;
    /** @brief Unit access. @throws cException if index >= length(). */
    char16 operator [] (uint index) const;

    /** @brief Remove every unit. */
    void clear();
    /** @brief Append one unit. */
    void append(char16 unit);
    /** @brief Append 'length' units. */
    void append(const char16* str, uint length);
    /** @brief Append another string. */
    void append(const cString16& other);
    /** @brief Append the code point (surrogate pair when above U+FFFF; an
     *    invalid code point becomes U+FFFD). */
    void appendCodePoint(uint32 codePoint);

    /** @return True if both hold the same units. */
    bool operator == (const cString16& other) const;
    /** @return True if the strings differ. */
    bool operator != (const cString16& other) const;

    /**
     * @brief Decode UTF-8 text (invalid sequences become U+FFFD).
     * @param invalid Optional: set when something was replaced.
     */
    static cString16 fromUtf8(const char* utf8, uint length,
                              bool* invalid = NULL);
    /** @brief Decode UTF-8 text held in a cNString. */
    static cString16 fromUtf8(const cNString& utf8, bool* invalid = NULL);
    /** @brief Encode as UTF-8 (lone surrogates become U+FFFD). */
    cNString toUtf8(bool* invalid = NULL) const;

private:
    // Always size >= 1 and the last element is 0
    cArray<char16> m_units;
};

/** @} */

#endif // __TBA_STL_UTF16_H
