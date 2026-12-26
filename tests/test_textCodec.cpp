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

#include "xStl/data/textCodec.h"

#define CODEC_TEST(condition) do { if (!(condition)) return __LINE__; } while (0)

static bool roundTrip(const char* label, const uint8* sample, uint length,
                      const cString16& expected)
{
    cString16 decoded;
    cBuffer encoded;
    const cString name(label);
    if (!cTextCodec::decode(name, sample, length, decoded) || decoded != expected ||
        !cTextCodec::encode(name, decoded, encoded) || encoded.getSize() != length)
        return false;
    for (uint i = 0; i < length; ++i)
        if (encoded[i] != sample[i]) return false;
    return true;
}

int main()
{
    const char16 japanese[] = { 0x65E5, 0x672C };
    const char16 chinese[] = { 0x4E2D, 0x6587 };
    const char16 korean[] = { 0xD55C, 0xAD6D };
    const cString16 ja(japanese, 2), zh(chinese, 2), ko(korean, 2);
    const uint8 sjis[] = { 0x93, 0xFA, 0x96, 0x7B };
    const uint8 gb[] = { 0xD6, 0xD0, 0xCE, 0xC4 };
    const uint8 big5[] = { 0xA4, 0xA4, 0xA4, 0xE5 };
    const uint8 euckr[] = { 0xC7, 0xD1, 0xB1, 0xB9 };
    CODEC_TEST(roundTrip("Shift_JIS", sjis, sizeof(sjis), ja));
    CODEC_TEST(roundTrip("GB18030", gb, sizeof(gb), zh));
    CODEC_TEST(roundTrip("Big5", big5, sizeof(big5), zh));
    CODEC_TEST(roundTrip("EUC-KR", euckr, sizeof(euckr), ko));

    cString16 decoded;
    cBuffer output;
    CODEC_TEST(!cTextCodec::decode(cString::dup("a", 128), sjis, 1, decoded));
    const cString unknown("not-a-real-codec");
    CODEC_TEST(!cTextCodec::decode(unknown, sjis, sizeof(sjis), decoded));
    CODEC_TEST(!cTextCodec::encode(unknown, ja, output));
    const uint8 invalid[] = { 0x82 };
    CODEC_TEST(!cTextCodec::decode(cString("Shift_JIS"), invalid, sizeof(invalid), decoded));
    CODEC_TEST(!cTextCodec::decode(cString("UTF-8"), NULL, 1, decoded));
    CODEC_TEST(!cTextCodec::decode(cString("UTF-8"), invalid, (uint)0x80000000U, decoded));
    const character nonAsciiLabel[] = { 'U', 'T', 'F', '-', 0x00E9, 0 };
    CODEC_TEST(!cTextCodec::decode(cString(nonAsciiLabel), invalid,
                                   sizeof(invalid), decoded));
    const char16 unsupported[] = { 0xD83D, 0xDE00 };
    CODEC_TEST(!cTextCodec::encode(cString("ISO-8859-1"), cString16(unsupported, 2), output));
    const char16 defaultIgnorables[] = { 0x200D, 0x200E, 0x200F, 0xFEFF };
    for (uint i = 0; i < 4; ++i)
        CODEC_TEST(!cTextCodec::encode(cString("ISO-8859-1"),
                                       cString16(&defaultIgnorables[i], 1), output));
    CODEC_TEST(cTextCodec::decode(cString("UTF-8"), NULL, 0, decoded) && decoded.isEmpty());
    CODEC_TEST(cTextCodec::encode(cString("UTF-8"), decoded, output) && output.getSize() == 0);
    return 0;
}
