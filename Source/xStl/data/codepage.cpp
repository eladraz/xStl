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
 * codepage.cpp
 *
 * Implementation file.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/data/codepage.h"

namespace {

// Bytes 0x80-0x9F of CP1252. The undefined five map to the C1 controls.
const char16 g_cp1252High[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
};

// Bytes 0x80-0xFF of CP437
const char16 g_cp437High[128] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
    0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
    0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
    0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
    0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
    0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
    0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
    0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
    0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
    0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
    0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0
};

char16 g_table1252[256];
char16 g_table437[256];
bool g_tablesReady = false;

void buildTables()
{
    if (g_tablesReady)
        return;
    for (uint i = 0; i < 256; i++)
    {
        g_table1252[i] = (char16)i;
        g_table437[i] = (char16)i;
    }
    for (uint i = 0; i < 32; i++)
        g_table1252[0x80 + i] = g_cp1252High[i];
    for (uint i = 0; i < 128; i++)
        g_table437[0x80 + i] = g_cp437High[i];
    g_tablesReady = true;
}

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
    return (id == CP437) || (id == CP1252);
}

const char16* cCodePage::getTable(Id id)
{
    buildTables();
    if (id == CP1252)
        return g_table1252;
    if (id == CP437)
        return g_table437;
    XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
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

        uint8 out = defaultChar;
        bool found = false;
        if (u < 0x10000)
        {
            // Identity range first (ASCII is the same in both pages)
            if (u < 0x80)
            {
                out = (uint8)u;
                found = true;
            } else
            {
                for (uint b = 0x80; b < 256; b++)
                {
                    if (table[b] == u)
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
                    out = fit;
                    found = true;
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
    uint need = fromUtf16(id, str.getBuffer(), str.length(), NULL, 0,
                          defaultChar, bestFit, usedDefaultChar);
    if (need == 0)
        return result;
    result.changeLength(need);
    fromUtf16(id, str.getBuffer(), str.length(), (uint8*)result.getBuffer(),
              need, defaultChar, bestFit, NULL);
    return result;
}
