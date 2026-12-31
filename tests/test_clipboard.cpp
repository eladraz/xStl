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
 * test_clipboard.cpp
 *
 * Exercise only the process-local clipboard, never a user's system clipboard.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/os/clipboard.h"

int main()
{
    cArray<uint8> output;
    output.append('x');
    if (cClipboard::getText(output) || output.getSize()) return 1;

    cArray<uint8> input;
    if (!cClipboard::setText(input) || !cClipboard::getText(output) || output.getSize()) return 2;

    const uint8 text[] = { 'A', 0xd7, 0x90, 0xf0, 0x9f, 0x98, 0x80 };
    for (uint i = 0; i < sizeof(text); ++i) input.append(text[i]);
    if (!cClipboard::setText(input)) return 3;
    input[0] = 0;
    if (cClipboard::setText(input)) return 4;
    input[0] = 0xff;
    if (cClipboard::setText(input)) return 5;
    if (!cClipboard::getText(output) || output.getSize() != sizeof(text)) return 6;
    for (uint i = 0; i < sizeof(text); ++i)
        if (output[i] != text[i]) return 7;
    output[0] = 'B';
    if (!cClipboard::getText(input) || input[0] != 'A') return 8;
    return 0;
}
