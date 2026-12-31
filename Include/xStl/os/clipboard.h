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

#ifndef XSTL_OS_CLIPBOARD_H
#define XSTL_OS_CLIPBOARD_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file clipboard.h
 * @brief Exchange plain text as counted UTF-8 bytes.
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/data/array.h"

/**
 * @brief Read and write clipboard text without a window-system dependency on Unix.
 *
 * @details Windows uses the system Unicode clipboard and macOS uses the general
 *    pasteboard. Call from the application's UI thread on these platforms.
 *    Windows expands bare LF to CRLF before applying the size limit and
 *    preserves CRLF when reading. Other platforms do not change line endings.
 *    Other Unix systems, including Linux, keep a process-local copy only.
 *    They do not contact X11 or Wayland, share data with other applications,
 *    or retain it after process exit. The local clipboard starts without text.
 *    Enable XSTL_CLIPBOARD when building with CMake.
 */
class cClipboard
{
public:
    /** @brief Maximum UTF-8 payload in bytes, excluding any native terminator. */
    enum { MAX_TEXT_BYTES = 16 * 1024 * 1024 };

    /**
     * @brief Replace the clipboard contents with a copy of the supplied text.
     *
     * @param bytes Valid UTF-8 without a terminating or embedded NUL. An empty
     *    array represents empty text. The caller retains ownership.
     * @return True on success. Invalid input or more than MAX_TEXT_BYTES bytes
     *    returns false before changing the clipboard. A native write failure
     *    may leave the clipboard empty.
     */
    static bool setText(const cArray<uint8>& bytes);

    /**
     * @brief Copy the current clipboard text into a caller-owned array.
     *
     * @param bytes Receives UTF-8 without a terminator. Empty on failure.
     * @return True for readable text, including an empty string. False if
     *    text is absent, inaccessible, malformed or exceeds MAX_TEXT_BYTES.
     */
    static bool getText(cArray<uint8>& bytes);

private:
    cClipboard();
};

/** @} */

#endif // XSTL_OS_CLIPBOARD_H
