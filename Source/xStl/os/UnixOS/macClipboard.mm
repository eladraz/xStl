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

/**
 * @file macClipboard.mm
 * @brief macOS clipboard text implementation.
 * @author Elad Raz
 */

#import <AppKit/AppKit.h>

// Keep the SDK's BOOL and truth values distinct from the Win32 aliases.
#pragma push_macro("TRUE")
#pragma push_macro("FALSE")
#undef TRUE
#undef FALSE
#define BOOL XSTL_WINDOWS_BOOL
#include "xStl/types.h"
#undef BOOL
#pragma pop_macro("TRUE")
#pragma pop_macro("FALSE")
#include "xStl/os/clipboard.h"

bool cClipboard::setText(const cArray<uint8>& bytes)
{
    if (bytes.getSize() > MAX_TEXT_BYTES)
        return false;
    for (uint i = 0; i < bytes.getSize(); ++i)
    {
        if (bytes[i] == 0)
            return false;
    }

    @autoreleasepool
    {
        NSString* text = @"";
        if (bytes.getSize())
            text = [[NSString alloc] initWithBytes:bytes.getBuffer()
                                           length:bytes.getSize()
                                         encoding:NSUTF8StringEncoding];
        NSPasteboardItem* item = [[NSPasteboardItem alloc] init];
        if (!text || ![item setString:text forType:NSPasteboardTypeString])
            return false;
        NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
        [pasteboard clearContents];
        return [pasteboard writeObjects:@[item]];
    }
}

bool cClipboard::getText(cArray<uint8>& bytes)
{
    bytes.changeSize(0);
    @autoreleasepool
    {
        NSData* data = [[NSPasteboard generalPasteboard] dataForType:NSPasteboardTypeString];
        if (!data || data.length > MAX_TEXT_BYTES ||
            ![[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding])
            return false;
        const uint8* source = (const uint8*)data.bytes;
        for (NSUInteger i = 0; i < data.length; ++i)
            if (!source[i]) return false;
        bytes.changeSize((uint)data.length);
        if (data.length) [data getBytes:bytes.getBuffer() length:data.length];
        return true;
    }
}
