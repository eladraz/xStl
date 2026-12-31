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
 * @file winClipboard.cpp
 * @brief Windows clipboard text implementation.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/types.h"
#include "xStl/os/clipboard.h"

#include <windows.h>

class cClipboardOpenGuard
{
public:
    explicit cClipboardOpenGuard(bool opened) : m_opened(opened) {}
    ~cClipboardOpenGuard()
    {
        if (m_opened)
            CloseClipboard();
    }

private:
    bool m_opened;
};

class cClipboardGlobalLockGuard
{
public:
    explicit cClipboardGlobalLockGuard(HGLOBAL memory) :
        m_memory(memory), m_data(GlobalLock(memory)) {}
    ~cClipboardGlobalLockGuard()
    {
        if (m_data != NULL)
            GlobalUnlock(m_memory);
    }

    void* getData() const { return m_data; }

private:
    HGLOBAL m_memory;
    void* m_data;
};

static HWND g_clipboardMessageWindow = NULL;

static HWND clipboardOwnerWindow()
{
    HWND active = GetActiveWindow();
    if ((active != NULL) && IsWindow(active))
    {
        DWORD processId = 0;
        GetWindowThreadProcessId(active, &processId);
        if (processId == GetCurrentProcessId())
            return active;
    }

    if ((g_clipboardMessageWindow == NULL) || !IsWindow(g_clipboardMessageWindow))
    {
        g_clipboardMessageWindow = CreateWindowEx(0, TEXT("STATIC"), TEXT("xStl clipboard owner"),
                                                  0, 0, 0, 0, 0, HWND_MESSAGE, NULL,
                                                  GetModuleHandle(NULL), NULL);
    }
    return g_clipboardMessageWindow;
}

bool cClipboard::setText(const cArray<uint8>& bytes)
{
    if (bytes.getSize() > MAX_TEXT_BYTES)
        return false;
    uint extra = 0;
    for (uint i = 0; i < bytes.getSize(); ++i)
    {
        if (bytes[i] == 0)
            return false;
        if (bytes[i] == '\n' && (!i || bytes[i - 1] != '\r'))
            ++extra;
    }
    if (bytes.getSize() + extra > MAX_TEXT_BYTES)
        return false;

    int inputLength = (int)bytes.getSize();
    int wideLength = 0;
    if (inputLength > 0)
    {
        wideLength = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                         (const char*)bytes.getBuffer(), inputLength,
                                         NULL, 0);
        if (wideLength == 0)
            return false;
    }

    cArray<WCHAR> wide;
    wide.changeSize((uint)wideLength);
    if ((inputLength > 0) &&
        (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                             (const char*)bytes.getBuffer(), inputLength,
                             wide.getBuffer(), wideLength) != wideLength))
        return false;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)(wideLength + extra + 1) * sizeof(WCHAR));
    if (memory == NULL)
        return false;
    {
        cClipboardGlobalLockGuard lock(memory);
        WCHAR* destination = (WCHAR*)lock.getData();
        if (destination == NULL)
        {
            GlobalFree(memory);
            return false;
        }
        // CF_UNICODETEXT uses CRLF. Preserve already paired line endings.
        for (uint i = 0; i < (uint)wideLength; ++i)
        {
            if (wide[i] == '\n' && (!i || wide[i - 1] != '\r'))
                *destination++ = '\r';
            *destination++ = wide[i];
        }
        *destination = 0;
    }

    HWND owner = clipboardOwnerWindow();
    if ((owner == NULL) || !OpenClipboard(owner))
    {
        GlobalFree(memory);
        return false;
    }
    cClipboardOpenGuard clipboard(true);
    bool success = false;
    if (EmptyClipboard() && (SetClipboardData(CF_UNICODETEXT, memory) != NULL))
    {
        // The system owns the global memory after SetClipboardData succeeds.
        memory = NULL;
        success = true;
    }
    if (memory != NULL)
        GlobalFree(memory);
    return success;
}

bool cClipboard::getText(cArray<uint8>& bytes)
{
    bytes.changeSize(0);
    if (!OpenClipboard(NULL))
        return false;
    cClipboardOpenGuard clipboard(true);

    HANDLE handle = GetClipboardData(CF_UNICODETEXT);
    if (handle == NULL)
        return false;
    SIZE_T size = GlobalSize(handle);
    cClipboardGlobalLockGuard lock((HGLOBAL)handle);
    const WCHAR* source = (const WCHAR*)lock.getData();
    if ((source == NULL) || (size < sizeof(WCHAR)))
        return false;

    SIZE_T available = size / sizeof(WCHAR);
    SIZE_T scan = available;
    if (scan > (SIZE_T)MAX_TEXT_BYTES + 1)
        scan = (SIZE_T)MAX_TEXT_BYTES + 1;
    SIZE_T wideLength = 0;
    while ((wideLength < scan) && (source[wideLength] != 0))
        ++wideLength;
    bool terminated = wideLength < scan;
    if (terminated && (wideLength == 0))
        return true;

    int utf8Length = 0;
    if (terminated && (wideLength <= MAX_TEXT_BYTES))
    {
        utf8Length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, source,
                                         (int)wideLength, NULL, 0, NULL, NULL);
    }
    if ((utf8Length <= 0) || (utf8Length > (int)MAX_TEXT_BYTES))
        return false;

    cArray<uint8> result;
    result.changeSize((uint)utf8Length);
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, source, (int)wideLength,
                            (char*)result.getBuffer(), utf8Length, NULL, NULL) != utf8Length)
        return false;
    bytes = result;
    return true;
}
