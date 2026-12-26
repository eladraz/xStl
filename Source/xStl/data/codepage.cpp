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
/**
 * @file codepage.cpp
 * @brief Table-driven single-byte conversions for cCodePage.
 *
 * @details Decoding indexes the selected table directly. Encoding looks
 *    for an exact mapping before attempting an optional ASCII best fit.
 *    The fallback byte is supplied by the caller.
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/data/codepage.h"

namespace {

#include "codepage_tables.inc"

// Windows Hebrew. Preserve C1 controls and replace unassigned high bytes.
const char16 g_table1255[256] = {
    0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007,
    0x0008, 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x000E, 0x000F,
    0x0010, 0x0011, 0x0012, 0x0013, 0x0014, 0x0015, 0x0016, 0x0017,
    0x0018, 0x0019, 0x001A, 0x001B, 0x001C, 0x001D, 0x001E, 0x001F,
    0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027,
    0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,
    0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
    0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F,
    0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
    0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F,
    0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057,
    0x0058, 0x0059, 0x005A, 0x005B, 0x005C, 0x005D, 0x005E, 0x005F,
    0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067,
    0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
    0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077,
    0x0078, 0x0079, 0x007A, 0x007B, 0x007C, 0x007D, 0x007E, 0x007F,
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x008A, 0x2039, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x009A, 0x203A, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x20AA, 0x00A5, 0x00A6, 0x00A7,
    0x00A8, 0x00A9, 0x00D7, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7,
    0x00B8, 0x00B9, 0x00F7, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x05B0, 0x05B1, 0x05B2, 0x05B3, 0x05B4, 0x05B5, 0x05B6, 0x05B7,
    0x05B8, 0x05B9, 0xFFFD, 0x05BB, 0x05BC, 0x05BD, 0x05BE, 0x05BF,
    0x05C0, 0x05C1, 0x05C2, 0x05C3, 0x05F0, 0x05F1, 0x05F2, 0x05F3,
    0x05F4, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD,
    0x05D0, 0x05D1, 0x05D2, 0x05D3, 0x05D4, 0x05D5, 0x05D6, 0x05D7,
    0x05D8, 0x05D9, 0x05DA, 0x05DB, 0x05DC, 0x05DD, 0x05DE, 0x05DF,
    0x05E0, 0x05E1, 0x05E2, 0x05E3, 0x05E4, 0x05E5, 0x05E6, 0x05E7,
    0x05E8, 0x05E9, 0x05EA, 0xFFFD, 0xFFFD, 0x200E, 0x200F, 0xFFFD
};

// Latin-1 letters U+00C0..U+00FF -> ASCII base letter (0: none)
const char g_bestLatin1[64 + 1] =
    "AAAAAA\0CEEEEIIII"  "DNOOOOO\0OUUUUY\0\0"
    "aaaaaa\0ceeeeiiii"  "dnooooo\0ouuuuy\0y";
// Latin Extended-A U+0100..U+017F -> ASCII base letter (0: none)
const char g_bestLatinExtA[128 + 1] =
    "AaAaAaCcCcCcCcDd"  "DdEeEeEeEeEeGgGg"
    "GgGgHhHhIiIiIiIi"  "Ii\0\0JjKk\0LlLlLlL"
    "lLlNnNnNn\0\0\0OoOo"  "Oo\0\0RrRrRrSsSsSs"
    "SsTtTtTtUuUuUuUu"  "UuUuWwYyYZzZzZzs";

// A close ASCII character for 'u' or 0
uint8 bestFitAscii(uint32 u)
{
    if ((u >= 0xC0) && (u <= 0xFF))
        return (uint8)g_bestLatin1[u - 0xC0];
    if ((u >= 0x100) && (u <= 0x17F))
        return (uint8)g_bestLatinExtA[u - 0x100];
    if (((u >= 0x2010) && (u <= 0x2015)) || (u == 0x2212))
        return '-';
    if (((u >= 0x2000) && (u <= 0x200A)) || (u == 0x202F))
        return ' ';
    switch (u)
    {
    case 0x2024: return '.';
    case 0x2032: return '\'';
    case 0x2035: return '`';
    case 0x2044: return '/';
    default: break;
    }
    if ((u >= 0xFF01) && (u <= 0xFF5E))
        return (uint8)(u - 0xFF01 + 0x21);
    return 0;
}

} // anonymous namespace

bool cCodePage::isSupported(uint id)
{
    switch (id)
    {
    case CP437:
    case CP720:
    case CP737:
    case CP775:
    case CP850:
    case CP852:
    case CP855:
    case CP856:
    case CP857:
    case CP858:
    case CP860:
    case CP861:
    case CP862:
    case CP863:
    case CP864:
    case CP865:
    case CP866:
    case CP869:
    case CP874:
    case CP1250:
    case CP1251:
    case CP1252:
    case CP1253:
    case CP1254:
    case CP1255:
    case CP1256:
    case CP1257:
    case CP1258:
    case CP10000:
    case CP10006:
    case CP10007:
    case CP10029:
    case CP10079:
    case CP10081:
    case CP10082:
    case CP20866:
    case CP21866:
    case CP28591:
    case CP28592:
    case CP28593:
    case CP28594:
    case CP28595:
    case CP28596:
    case CP28597:
    case CP28598:
    case CP28599:
    case CP28600:
    case CP28601:
    case CP28603:
    case CP28604:
    case CP28605:
    case CP28606:
        return true;
    default: return false;
    }
}

const char16* cCodePage::getTable(Id id)
{
    switch (id)
    {
    case CP437: return g_table437;
    case CP720: return g_table720;
    case CP737: return g_table737;
    case CP775: return g_table775;
    case CP850: return g_table850;
    case CP852: return g_table852;
    case CP855: return g_table855;
    case CP856: return g_table856;
    case CP857: return g_table857;
    case CP858: return g_table858;
    case CP860: return g_table860;
    case CP861: return g_table861;
    case CP862: return g_table862;
    case CP863: return g_table863;
    case CP864: return g_table864;
    case CP865: return g_table865;
    case CP866: return g_table866;
    case CP869: return g_table869;
    case CP874: return g_table874;
    case CP1250: return g_table1250;
    case CP1251: return g_table1251;
    case CP1252: return g_table1252;
    case CP1253: return g_table1253;
    case CP1254: return g_table1254;
    case CP1255: return g_table1255;
    case CP1256: return g_table1256;
    case CP1257: return g_table1257;
    case CP1258: return g_table1258;
    case CP10000: return g_table10000;
    case CP10006: return g_table10006;
    case CP10007: return g_table10007;
    case CP10029: return g_table10029;
    case CP10079: return g_table10079;
    case CP10081: return g_table10081;
    case CP10082: return g_table10082;
    case CP20866: return g_table20866;
    case CP21866: return g_table21866;
    case CP28591: return g_table28591;
    case CP28592: return g_table28592;
    case CP28593: return g_table28593;
    case CP28594: return g_table28594;
    case CP28595: return g_table28595;
    case CP28596: return g_table28596;
    case CP28597: return g_table28597;
    case CP28598: return g_table28598;
    case CP28599: return g_table28599;
    case CP28600: return g_table28600;
    case CP28601: return g_table28601;
    case CP28603: return g_table28603;
    case CP28604: return g_table28604;
    case CP28605: return g_table28605;
    case CP28606: return g_table28606;
    default: XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
}

uint cCodePage::toUtf16(Id id, const uint8* src, uint srcLength,
                        char16* dst, uint dstCapacity)
{
    const char16* table = getTable(id);
    if (dst != NULL)
    {
        uint n = (srcLength < dstCapacity) ? srcLength : dstCapacity;
        for (uint i = 0; i < n; i++)
            dst[i] = table[src[i]];
    }
    return srcLength;
}

uint cCodePage::fromUtf16(Id id, const char16* src, uint srcLength,
                          uint8* dst, uint dstCapacity,
                          uint8 defaultChar, bool bestFit,
                          bool* usedDefaultChar)
{
    const char16* table = getTable(id);
    bool usedDefault = false;
    uint need = 0;
    uint i = 0;
    while (i < srcLength)
    {
        uint32 u = src[i++];
        if ((u >= 0xD800) && (u <= 0xDBFF) && (i < srcLength) &&
            (src[i] >= 0xDC00) && (src[i] <= 0xDFFF))
        {
            // A pair is one (unrepresentable) code point
            i++;
            u = 0x10000;
        }

                // U+FFFD marks undefined entries. Never encode it by selecting
                // an arbitrary undefined byte from the page.
        uint8 out = defaultChar;
        bool found = false;
        if (u < 0x10000)
        {
            // Use the identity mapping only when this page actually has it.
            if ((u < 0x80) && (table[u] == u))
            {
                out = (uint8)u;
                found = true;
            } else
            {
                for (uint b = 0; b < 256; b++)
                {
                    if ((table[b] == u) && (u != 0xFFFD))
                    {
                        out = (uint8)b;
                        found = true;
                        break;
                    }
                }
            }
            if (!found && bestFit)
            {
                uint8 fit = bestFitAscii(u);
                if (fit != 0)
                {
                    for (uint b = 0; b < 256; b++)
                    {
                        if (table[b] == fit)
                        {
                            out = (uint8)b;
                            found = true;
                            break;
                        }
                    }
                }
            }
        }
        if (!found)
            usedDefault = true;
        if ((dst != NULL) && (need < dstCapacity))
            dst[need] = out;
        need++;
    }
    if (usedDefaultChar != NULL)
        *usedDefaultChar = usedDefault;
    return need;
}

cString16 cCodePage::toString16(Id id, const uint8* src, uint srcLength)
{
    cString16 result;
    if (srcLength == 0)
        return result;
    const char16* table = getTable(id);
    for (uint i = 0; i < srcLength; i++)
        result.append(table[src[i]]);
    return result;
}

cNString cCodePage::fromString16(Id id, const cString16& str,
                                 uint8 defaultChar, bool bestFit,
                                 bool* usedDefaultChar)
{
    cNString result;
    // A surrogate pair produces a single fallback byte. The unit count
    // bounds the output, so only one reverse lookup pass is needed.
    result.changeLength(str.length());
    uint written = fromUtf16(id, str.getBuffer(), str.length(),
                            (uint8*)result.getBuffer(), result.length(),
                            defaultChar, bestFit, usedDefaultChar);
    result.changeLength(written);
    return result;
}
