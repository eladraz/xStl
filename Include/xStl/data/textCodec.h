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
 * POSSIBILITY OF SUCH DAMAGE.
 */
#ifndef XSTL_DATA_TEXT_CODEC_H
#define XSTL_DATA_TEXT_CODEC_H

/**
 * @addtogroup xstl_data_strings
 * @{
 */

/**
 * @file textCodec.h
 * @brief Conversion between named encodings and UTF-16.
 *
 * @details Build with XSTL_ICU enabled to link these functions. For
 *    single-byte encodings, cCodePage also works without ICU.
 *
 * @author Elad Raz
 */

#include "xStl/data/string.h"
#include "xStl/data/utf16.h"
#include "xStl/data/sarray.h"

/**
 * @brief Convert complete buffers with an ICU converter selected by name.
 *
 * Each call opens a converter. A false result leaves the caller's output
 * unchanged. Both directions preserve embedded NULs.
 */
class cTextCodec
{
public:
    /**
     * @brief Decode a byte sequence to UTF-16.
     *
     * @param label ICU encoding name or alias, from 1 to 127 ASCII characters.
     * @param data Input bytes. May be NULL when length is zero.
     * @param length Byte count, at most 2147483647.
     * @param output Receives the decoded code units on success.
     * @return False for invalid arguments, an unavailable converter or a
     *    conversion error such as a truncated multibyte character.
     */
    static bool decode(const cString& label, const uint8* data, uint length,
                       cString16& output);

    /**
     * @brief Encode a UTF-16 string without substituting missing characters.
     *
     * @param label ICU encoding name or alias, from 1 to 127 ASCII characters.
     * @param text Input string, at most 2147483647 UTF-16 code units.
     * @param output Receives the encoded bytes without a trailing terminator.
     * @return True on success. An unknown encoding, malformed input or an
     *    unrepresentable character causes the conversion to fail.
     */
    static bool encode(const cString& label, const cString16& text,
                       cBuffer& output);
};

/** @} */

#endif
