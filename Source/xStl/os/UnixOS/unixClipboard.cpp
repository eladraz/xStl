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

/*
 * unixClipboard.cpp
 *
 * Process-local clipboard for Unix targets without a native pasteboard.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/os/clipboard.h"
#include "xStl/data/utf16.h"
#include "xStl/os/lock.h"
#include "xStl/os/mutex.h"

namespace
{
    struct cLocalClipboard
    {
        cMutex lock;
        cArray<uint8> text;
        bool hasText = false;
    };

    cLocalClipboard& localClipboard()
    {
        static cLocalClipboard state;
        return state;
    }
}

bool cClipboard::setText(const cArray<uint8>& bytes)
{
    if (bytes.getSize() > MAX_TEXT_BYTES)
        return false;
    for (uint i = 0; i < bytes.getSize(); ++i)
        if (!bytes[i]) return false;
    if (bytes.getSize())
    {
        bool invalid = false;
        cUtf16::utf8ToUtf16(bytes.getBuffer(), bytes.getSize(), NULL, 0, &invalid);
        if (invalid) return false;
    }

    cLocalClipboard& state = localClipboard();
    cLock lock(state.lock);
    state.text = bytes;
    state.hasText = true;
    return true;
}

bool cClipboard::getText(cArray<uint8>& bytes)
{
    cLocalClipboard& state = localClipboard();
    cLock lock(state.lock);
    bytes = state.text;
    return state.hasText;
}
