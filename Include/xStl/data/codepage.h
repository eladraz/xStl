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
 * @brief Single-byte code pages (CP1252, CP437) <-> UTF-16.
 *
 * @details Full 256-entry tables in the Windows flavour: every byte maps to a
 *    code point. In particular the five bytes that are undefined in CP1252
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
        CP437  = 437,   ///< OEM United States (CP_OEMCP of the guest)
        CP1252 = 1252   ///< ANSI Latin 1 (CP_ACP of the guest)
    };

    /** @return True if 'id' is a supported code page number. */
    static bool isSupported(uint id);

    /**
     * @brief The 256-entry byte -> UTF-16 table of a code page.
     * @throws cException (EXCEPTION_OUT_OF_RANGE) for an unsupported page.
     */
    static const char16* getTable(Id id);

    /**
     * @brief Convert bytes to UTF-16 (one unit per byte, always).
     * @return srcLength.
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
     * @param usedDefaultChar Optional: set to whether defaultChar was used.
     * @return The number of bytes the whole input needs.
     */
    static uint fromUtf16(Id id, const char16* src, uint srcLength,
                          uint8* dst, uint dstCapacity,
                          uint8 defaultChar = '?', bool bestFit = false,
                          bool* usedDefaultChar = NULL);

    /** @brief Convert bytes to a cString16. */
    static cString16 toString16(Id id, const uint8* src, uint srcLength);
    /** @brief Convert a cString16 to bytes (see fromUtf16). */
    static cNString fromString16(Id id, const cString16& str,
                                 uint8 defaultChar = '?', bool bestFit = false,
                                 bool* usedDefaultChar = NULL);
};

/** @} */

#endif // __TBA_STL_CODEPAGE_H
