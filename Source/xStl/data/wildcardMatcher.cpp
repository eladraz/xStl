/*
 * Copyright (c) 2008-2016, Integrity Project Ltd. All rights reserved.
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
 * wildcardMatcher.cpp
 *
 * Implementation file.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/string.h"
#include "xStl/data/wildcardMatcher.h"

bool cWildcardMatcher::match(const cString& string,
                             const cString& wildcardPattern,
                             bool isCaseSensitive)
{
    const character* input = string.getBuffer();
    const character* pattern = wildcardPattern.getBuffer();
    const uint size = string.length(), count = wildcardPattern.length();
    uint i = 0, j = 0, star = MAX_UINT, retry = 0;
    while (i < size)
    {
        if (j < count && pattern[j] == XSTL_CHAR('*'))
        {
            // Retry only the suffix after the most recent star.
            star = j++;
            if (j == count)
                return true;
            retry = i;
        }
        else if (j < count && (pattern[j] == XSTL_CHAR('?') ||
                 input[i] == pattern[j] ||
                 (!isCaseSensitive && cChar::getUppercase(input[i]) ==
                                      cChar::getUppercase(pattern[j]))))
        {
            ++i;
            ++j;
        }
        else if (star != MAX_UINT)
        {
            i = ++retry;
            j = star + 1;
        }
        else
            return false;
    }
    while (j < count && pattern[j] == XSTL_CHAR('*'))
        ++j;
    return j == count;
}
