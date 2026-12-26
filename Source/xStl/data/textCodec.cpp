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

/**
 * @file textCodec.cpp
 * @brief Strict ICU conversions for cTextCodec.
 *
 * @details Convert into temporary storage and publish it only after the
 *    converter has consumed the whole input. This keeps the previous
 *    output available to the caller when a conversion fails.
 *
 * @author Elad Raz
 */
#include "xStl/data/textCodec.h"

#define U_SHOW_CPLUSPLUS_API 0
#include <unicode/ucnv.h>
#include "xStl/utils/move.h"

namespace {
// Only conversion errors should fail the operation. ICU also calls this
// handler when resetting, cloning or closing the converter.
void U_CALLCONV failUnrepresentable(const void*, UConverterFromUnicodeArgs*,
                         const UChar*, int32, UChar32,
                         UConverterCallbackReason reason, UErrorCode* error)
{
    if (reason == UCNV_UNASSIGNED || reason == UCNV_ILLEGAL ||
        reason == UCNV_IRREGULAR)
        *error = U_INVALID_CHAR_FOUND;
}

/**
 * @brief Own a converter and its error callbacks for one conversion.
 *
 * get() returns NULL if the name lookup or either callback setup fails.
 * Keeping this object local isolates the state of multibyte encodings.
 */
class cConverter
{
public:
    explicit cConverter(const char* name) : m_converter(NULL)
    {
        UErrorCode status = U_ZERO_ERROR;
        m_converter = ucnv_open(name, &status);
        if (U_FAILURE(status)) m_converter = NULL;
        if (m_converter != NULL)
        {
            status = U_ZERO_ERROR;
            ucnv_setToUCallBack(m_converter, UCNV_TO_U_CALLBACK_STOP, NULL,
                                NULL, NULL, &status);
            if (U_FAILURE(status))
            {
                ucnv_close(m_converter);
                m_converter = NULL;
                return;
            }
            status = U_ZERO_ERROR;
            ucnv_setFromUCallBack(m_converter, failUnrepresentable, NULL,
                                  NULL, NULL, &status);
            if (U_FAILURE(status))
            {
                ucnv_close(m_converter);
                m_converter = NULL;
            }
        }
    }
    ~cConverter() { if (m_converter != NULL) ucnv_close(m_converter); }
    UConverter* get() const { return m_converter; }
private:
    UConverter* m_converter;
    cConverter(const cConverter&);
    cConverter& operator=(const cConverter&);
};

// Reject embedded NULs before passing a length-delimited label to ICU's
// NUL-terminated converter lookup.
bool getLabel(const cString& label, cSArray<char>& name)
{
    if (label.length() == 0 || label.length() > 127)
        return false;
    name.changeSize(label.length() + 1);
    for (uint i = 0; i < label.length(); ++i)
    {
        const uint32 unit = (uint32)label[i];
        if (unit == 0 || unit > 0x7F) return false;
        name[i] = (char)unit;
    }
    name[label.length()] = '\0';
    return true;
}
}

bool cTextCodec::decode(const cString& label, const uint8* data, uint length,
                        cString16& output)
{
    if ((length != 0 && data == NULL) || length > 0x7fffffffU)
        return false;
    cSArray<char> name;
    if (!getLabel(label, name)) return false;
    cConverter converter(name.getBuffer());
    if (converter.get() == NULL) return false;

    UErrorCode status = U_ZERO_ERROR;
    // Preflight counts UTF-16 units. Reserve one extra unit for ICU's
    // terminator, which is excluded from the cString16 length.
    int32 needed = ucnv_toUChars(converter.get(), NULL, 0,
        reinterpret_cast<const char*>(data), (int32)length, &status);
    if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return false;
    if (needed < 0 || needed == 0x7fffffff) return false;
    cSArray<UChar> units((uint)needed + 1);
    status = U_ZERO_ERROR;
    int32 written = ucnv_toUChars(converter.get(), &units[0], needed + 1,
        reinterpret_cast<const char*>(data), (int32)length, &status);
    if (U_FAILURE(status) || written != needed) return false;
    cSArray<char16> resultUnits((uint)written);
    for (int32 i = 0; i < written; ++i)
        resultUnits[(uint)i] = (char16)units[(uint)i];
    cString16 result(resultUnits.getBuffer(), (uint)written);
    output = t_move(result);
    return true;
}

bool cTextCodec::encode(const cString& label, const cString16& text,
                        cBuffer& output)
{
    if (text.length() > 0x7fffffffU) return false;
    cSArray<char> name;
    if (!getLabel(label, name)) return false;
    cConverter converter(name.getBuffer());
    if (converter.get() == NULL) return false;

    UErrorCode status = U_ZERO_ERROR;
    cSArray<UChar> source((uint)text.length());
    for (uint i = 0; i < text.length(); ++i)
        source[i] = (UChar)text[i];
    // Here the required size is in bytes. The caller receives a binary
    // buffer, so there is no extra byte for a C string terminator.
    int32 needed = ucnv_fromUChars(converter.get(), NULL, 0, source.getBuffer(),
                                    (int32)text.length(), &status);
    if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return false;
    if (needed < 0) return false;
    cBuffer result((uint)needed);
    status = U_ZERO_ERROR;
    int32 written = ucnv_fromUChars(converter.get(),
        reinterpret_cast<char*>(result.getBuffer()), needed, source.getBuffer(),
        (int32)text.length(), &status);
    if (U_FAILURE(status) || written != needed) return false;
    output = t_move(result);
    return true;
}
