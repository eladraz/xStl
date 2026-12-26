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


#ifndef __TBA_STL_CODEPAGE_H
#define __TBA_STL_CODEPAGE_H

/**
 * @addtogroup xstl_data_strings
 * @{
 */

/**
 * @file codepage.h
 * @brief Single-byte code pages <-> UTF-16.
 *
 * @details Full immutable 256-entry tables: every byte maps to a code point.
 *    Undefined bytes map to U+FFFD except Windows C1 bytes, which retain
 *    their control value. In particular the five bytes that are undefined in CP1252
 *    (0x81 0x8D 0x8F 0x90 0x9D) map to the C1 control with the same value
 *    (U+0081 ...), as MultiByteToWideChar does, and CP437 bytes 0x00-0x1F and
 *    0x7F are the plain controls.
 *
 *    The conversions use the calling convention of utf16.h (the result is the
 *    number of output units needed, dst == NULL counts only, whole characters
 *    are written).
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/data/utf16.h"

/**
 * @brief Single-byte code page conversions.
 */
class cCodePage
{
public:
    /** @brief The supported code pages (the Windows code page numbers). */
    enum Id
    {
        CP437 = 437, ///< cp437
        CP720 = 720, ///< cp720
        CP737 = 737, ///< cp737
        CP775 = 775, ///< cp775
        CP850 = 850, ///< cp850
        CP852 = 852, ///< cp852
        CP855 = 855, ///< cp855
        CP856 = 856, ///< cp856
        CP857 = 857, ///< cp857
        CP858 = 858, ///< cp858
        CP860 = 860, ///< cp860
        CP861 = 861, ///< cp861
        CP862 = 862, ///< cp862
        CP863 = 863, ///< cp863
        CP864 = 864, ///< cp864
        CP865 = 865, ///< cp865
        CP866 = 866, ///< cp866
        CP869 = 869, ///< cp869
        CP874 = 874, ///< cp874
        CP1250 = 1250, ///< cp1250
        CP1251 = 1251, ///< cp1251
        CP1252 = 1252, ///< cp1252
        CP1253 = 1253, ///< cp1253
        CP1254 = 1254, ///< cp1254
        CP1255 = 1255, ///< cp1255
        CP1256 = 1256, ///< cp1256
        CP1257 = 1257, ///< cp1257
        CP1258 = 1258, ///< cp1258
        CP10000 = 10000, ///< mac_roman
        CP10006 = 10006, ///< mac_greek
        CP10007 = 10007, ///< mac_cyrillic
        CP10029 = 10029, ///< mac_latin2
        CP10079 = 10079, ///< mac_iceland
        CP10081 = 10081, ///< mac_turkish
        CP10082 = 10082, ///< mac_croatian
        CP20866 = 20866, ///< koi8_r
        CP21866 = 21866, ///< koi8_u
        CP28591 = 28591, ///< iso8859_1
        CP28592 = 28592, ///< iso8859_2
        CP28593 = 28593, ///< iso8859_3
        CP28594 = 28594, ///< iso8859_4
        CP28595 = 28595, ///< iso8859_5
        CP28596 = 28596, ///< iso8859_6
        CP28597 = 28597, ///< iso8859_7
        CP28598 = 28598, ///< iso8859_8
        CP28599 = 28599, ///< iso8859_9
        CP28600 = 28600, ///< iso8859_10
        CP28601 = 28601, ///< iso8859_11
        CP28603 = 28603, ///< iso8859_13
        CP28604 = 28604, ///< iso8859_14
        CP28605 = 28605, ///< iso8859_15
        CP28606 = 28606 ///< iso8859_16
    };

    /**
     * @brief Check a numeric code page identifier.
     * @param id Windows code page number.
     * @return True if this build has a conversion table for the page.
     */
    static bool isSupported(uint id);

    /**
     * @brief Access the byte-to-UTF-16 mapping.
     * @param id Code page to look up.
     * @return Immutable table of 256 code units indexed by unsigned byte.
     * @throws cException With EXCEPTION_OUT_OF_RANGE for an unsupported page.
     */
    static const char16* getTable(Id id);

    /**
     * @brief Decode one UTF-16 unit per input byte.
     * @param id Source code page.
     * @param src Input bytes.
     * @param srcLength Number of input bytes.
     * @param dst Destination buffer or NULL to count only.
     * @param dstCapacity Maximum number of code units to write.
     * @return The required unit count, equal to srcLength even on truncation.
     * @throws cException For an unsupported page.
     */
    static uint toUtf16(Id id, const uint8* src, uint srcLength,
                        char16* dst, uint dstCapacity);

    /**
     * @brief Convert UTF-16 to code page bytes (WideCharToMultiByte style).
     *
     * @details A code point (a surrogate pair counts as one) that the page
     *    can not represent becomes 'defaultChar' and sets *usedDefaultChar.
     *    With 'bestFit' the characters listed below are first mapped to a
     *    close ASCII substitute and do not count as "default used" (like the
     *    Windows best-fit tables): the Latin letters with diacritics that the
     *    page lacks (the base letter), the dashes U+2010-U+2015 and U+2212
     *    ('-'), the typographic spaces U+2000-U+200A and U+202F (' '), U+2024
     *    ('.'), U+2032 ('\''), U+2035 ('`'), U+2044 ('/'), U+FF01-U+FF5E (the
     *    full-width ASCII form).
     *
     * @param id Destination code page.
     * @param src UTF-16 input units.
     * @param srcLength Number of input units.
     * @param dst Output bytes or NULL to count only.
     * @param dstCapacity Maximum number of bytes to write.
     * @param defaultChar Replacement byte for unrepresentable code points.
     * @param bestFit Allow the ASCII substitutions listed above.
     * @param usedDefaultChar Optional flag set if a replacement was needed.
     * @throws cException For an unsupported page.
     * @return The number of bytes the whole input needs.
     */
    static uint fromUtf16(Id id, const char16* src, uint srcLength,
                          uint8* dst, uint dstCapacity,
                          uint8 defaultChar = '?', bool bestFit = false,
                          bool* usedDefaultChar = NULL);

    /**
     * @brief Decode a byte buffer into an owning UTF-16 string.
     * @param id Source code page.
     * @param src Input bytes.
     * @param srcLength Number of bytes, including any embedded NULs.
     * @return A string containing one code unit per byte.
     * @throws cException For an unsupported page with nonempty input.
     */
    static cString16 toString16(Id id, const uint8* src, uint srcLength);

    /**
     * @brief Encode an owning UTF-16 string using fromUtf16().
     * @param id Destination code page.
     * @param str Input text.
     * @param defaultChar Replacement byte for unrepresentable code points.
     * @param bestFit Allow the ASCII substitutions described by fromUtf16().
     * @param usedDefaultChar Optional flag set if a replacement was needed.
     * @return Encoded bytes, including any embedded NULs.
     * @throws cException For an unsupported page.
     */
    static cNString fromString16(Id id, const cString16& str,
                                 uint8 defaultChar = '?', bool bestFit = false,
                                 bool* usedDefaultChar = NULL);
};

/** @} */

#endif // __TBA_STL_CODEPAGE_H
