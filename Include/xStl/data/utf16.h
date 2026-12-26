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
     * @brief Encode a native string without an intermediate UTF-16 buffer.
     * @param text Native text. Wide builds combine UTF-16 surrogate pairs
     *    or read 32-bit scalar values. Invalid scalars become U+FFFD.
     * @return UTF-8 bytes in wide builds, or the original bytes in narrow builds.
     */
    static cNString toUtf8(const cString& text);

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
     * @brief Measure a NUL-terminated UTF-16 string.
     * @param str Input string or NULL.
     * @return Number of code units before the terminator, or zero for NULL.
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

    /**
     * @brief Copy a NUL-terminated UTF-16 string.
     * @param str Source string or NULL for an empty string.
     */
    cString16(const char16* str);

    /**
     * @brief Copy an explicitly sized sequence, including embedded NULs.
     * @param str Source buffer or NULL for an empty string.
     * @param length Number of code units to copy.
     */
    cString16(const char16* str, uint length);

    /**
     * @brief Measure the string.
     * @return Code unit count excluding the final terminator.
     */
    uint length() const;
    /** @return True when length() == 0. */
    bool isEmpty() const;

    /**
     * @brief Access the internal UTF-16 storage.
     * @return NUL-terminated buffer valid until the string changes.
     */
    const char16* getBuffer() const;

    /**
     * @brief Read one UTF-16 code unit.
     * @param index Zero-based code unit position.
     * @return The unit at the requested index.
     * @throws cException If index is outside the string.
     */
    char16 operator [] (uint index) const;

    /** @brief Remove every unit. */
    void clear();

    /**
     * @brief Append one UTF-16 code unit.
     * @param unit Unit to append, including a possible NUL.
     */
    void append(char16 unit);

    /**
     * @brief Append a sequence that may point into this string.
     * @param str First unit to copy. NULL has no effect.
     * @param length Number of code units to copy.
     * @throws cException If an internal slice exceeds the buffer or the
     *    resulting size cannot be represented.
     */
    void append(const char16* str, uint length);

    /**
     * @brief Append another string, including embedded NULs.
     * @param other String to append. May be this string itself.
     */
    void append(const cString16& other);

    /**
     * @brief Append a Unicode scalar as one or two UTF-16 units.
     * @param codePoint Scalar to encode. Invalid values become U+FFFD.
     */
    void appendCodePoint(uint32 codePoint);

    /**
     * @brief Compare the complete code unit sequences.
     * @param other String to compare with this one.
     * @return True if both strings have identical units.
     */
    bool operator == (const cString16& other) const;

    /**
     * @brief Compare the complete code unit sequences.
     * @param other String to compare with this one.
     * @return True if their lengths or units differ.
     */
    bool operator != (const cString16& other) const;

    /**
     * @brief Decode an explicitly sized UTF-8 sequence.
     * @param utf8 Input bytes, or NULL for an empty string.
     * @param length Number of input bytes.
     * @param invalid Optional flag set if a malformed sequence was replaced.
     * @return Decoded string with U+FFFD for malformed input.
     */
    static cString16 fromUtf8(const char* utf8, uint length,
                              bool* invalid = NULL);

    /**
     * @brief Decode all UTF-8 bytes in a narrow string.
     * @param utf8 Input bytes, including embedded NULs.
     * @param invalid Optional flag set if a malformed sequence was replaced.
     * @return Decoded string with U+FFFD for malformed input.
     */
    static cString16 fromUtf8(const cNString& utf8, bool* invalid = NULL);

    /**
     * @brief Encode the complete string as UTF-8.
     * @param invalid Optional flag set if an unpaired surrogate was replaced.
     * @return Encoded bytes with U+FFFD for unpaired surrogates.
     */
    cNString toUtf8(bool* invalid = NULL) const;

private:
    // Always size >= 1 and the last element is 0
    cArray<char16> m_units;
};

/** @} */

#endif // __TBA_STL_UTF16_H
