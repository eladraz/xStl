/*
 * Copyright (c) 2000-2026, Elad Raz. All rights reserved.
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
 * Neither the name of the copyright holder nor the names of its contributors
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
 * @file test_inflate.cpp
 * @brief Check stream compression and canonical alphabet policies.
 * @author Elad Raz
 */

#include "xStl/types.h"
#include "xStl/stream/huffman.h"
#include "xStl/stream/inflate.h"
#include "xStl/stream/memoryStream.h"
#include "xStl/stream/fileStream.h"

#define EXPECT(x) do { if (!(x)) return __LINE__; } while (0)

/** @brief Supply an exact sequence of code bits to the symbol decoder. */
class cCodeBits
{
public:
    /** @brief Borrow a zero-terminated sequence of binary digits. */
    explicit cCodeBits(const char* digits) : m_digits(digits) {}
    /** @brief Return a bit or signal end of input. */
    int readHuffmanBit() { return *m_digits ? *m_digits++ - '0' : -1; }

private:
    const char* m_digits; ///< Next bit in wire order.
};

/** @brief Exercise short writes and a downstream failure without external I/O. */
class cShortSink : public cMemoryStream
{
public:
    /** @brief Accept at most three bytes, or signal no progress. */
    virtual uint write(const void* buffer, uint length)
    {
        if (stalled) return 0;
        return cMemoryStream::write(buffer, length > 3 ? 3 : length);
    }
    bool stalled = false; ///< Simulate a full destination.
};

/** @brief Stop the encoder between blocks to exercise cancellation. */
class cEncodeProgress
{
public:
    /** @brief Abort on the second progress check. */
    static void cancel(void* context)
    {
        if (++*static_cast<uint*>(context) == 2)
            XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
};

int main(int argc, char** argv)
{
    // Optional interoperability fixture. The caller owns both temporary paths.
    if (argc == 4)
    {
        cFileStream input(cString(argv[1]), cFile::READ);
        cFileStream sink(cString(argv[2]), cFile::WRITE | cFile::CREATE | cFile::EXCLUSIVE);
        cBuffer source, encoded;
        input.readAllStream(source);
        EXPECT(cInflate::encode(encoded, source.getBuffer(), source.getSize(),
                                1024 * 1024) == source.getSize());
        sink.pipeWrite(encoded.getBuffer(), encoded.getSize());
        return 0;
    }
    if (argc == 3)
    {
        cFileStream input(cString(argv[1]), cFile::READ);
        cSmartPtr<basicIO> sink(new cFileStream(cString(argv[2]),
            cFile::WRITE | cFile::CREATE | cFile::EXCLUSIVE));
        cInflateStream encoder(sink, input.length());
        uint8 chunk[4093];
        while (!input.isEOS())
        {
            uint count = input.read(chunk, sizeof(chunk));
            EXPECT(count && encoder.write(chunk, count) == count);
            if (encoder.getPointer() == sizeof(chunk)) encoder.flush();
        }
        encoder.finish();
        return 0;
    }
    cBuffer raw(70000), packed, restored;
    for (uint i = 0; i < raw.getSize(); ++i) raw[i] = (uint8)(i % 11);
    packed.append((uint8)42);
    EXPECT(cInflate::encode(packed, raw.getBuffer(), raw.getSize(), 4096,
                            NULL, NULL, 16) == raw.getSize());
    EXPECT(packed[0] == 42 && packed.getSize() < 4096);
    EXPECT(cInflate::decode(restored, packed.getBuffer()+1, packed.getSize()-1,
                            raw.getSize(), NULL, NULL, 16) == packed.getSize()-1);
    EXPECT(restored.getSize() == raw.getSize());
    for (uint i = 0; i < raw.getSize(); ++i) EXPECT(raw[i] == restored[i]);
    cBuffer alias(raw);
    EXPECT(cInflate::encode(alias, alias.getBuffer(), raw.getSize(), 75000) == raw.getSize());
    EXPECT(alias.getSize() > raw.getSize());
    cBuffer aliasResult;
    uint32 appended = alias.getSize() - raw.getSize();
    EXPECT(cInflate::decode(aliasResult, alias.getBuffer() + raw.getSize(), appended,
                            raw.getSize()) == appended && aliasResult.getSize() == raw.getSize());
    for (uint i = 0; i < raw.getSize(); ++i) EXPECT(aliasResult[i] == raw[i]);
    cBuffer emptyMember;
    EXPECT(cInflate::encode(emptyMember, NULL, 0, 2) == 0 && emptyMember.getSize() == 2);
    for (uint i = 0; i < 4; ++i)
    {
        uint checks = 0;
        bool rejected = false;
        cBuffer target;
        target.append((uint8)42);
        XSTL_TRY
        {
            if (i == 0) cInflate::encode(target, NULL, 0, 2);
            if (i == 1) cInflate::encode(target, NULL, 1, 16);
            if (i == 2) cInflate::encode(target, NULL, 0, 16, NULL, NULL, 32769);
            if (i == 3) cInflate::encode(target, raw.getBuffer(), raw.getSize(), 4096,
                                         cEncodeProgress::cancel, &checks);
        }
        XSTL_CATCH(cException&) { rejected = true; }
        EXPECT(rejected && target[0] == 42 && (i != 3 || checks == 2));
    }
    cHuffman table;
    const uint8 lengths[] = { 2, 1, 0, 2 };
    cCodeBits bits("010111");
    EXPECT(table.build(lengths, 4));
    EXPECT(table.decode(bits) == 1 && table.decode(bits) == 0 && table.decode(bits) == 3);
    EXPECT(table.decode(bits) == -1);
    const uint8 one[] = { 0, 1 };
    EXPECT(!table.build(one, 2));
    EXPECT(table.build(one, 2, cHuffman::CONSTANT) && table.decode(bits) == 1);
    EXPECT(table.build(one, 2, cHuffman::SINGLE_BIT) && table.decode(bits) == -1);
    cCodeBits single("01");
    EXPECT(table.decode(single) == 1 && table.decode(single) == -1);
    EXPECT(table.build(one, 1, cHuffman::ALLOW_EMPTY) && table.decode(single) == -1);
    const uint8 excess[] = { 1, 1, 1 };
    EXPECT(!table.build(excess, 3) && !table.valid());
    const uint8 partial[] = { 1, 3 };
    EXPECT(!table.build(partial, 2, cHuffman::SINGLE_BIT));
    uint8 counts[16] = { 1, 0, 1 };
    const uint8 symbols[] = { 235, 17 };
    cCodeBits ordered("1000");
    EXPECT(table.buildOrdered(counts, symbols, 2));
    EXPECT(table.decode(ordered) == 17 && table.decode(ordered) == 235);
    counts[0] = 2;
    counts[2] = 0;
    EXPECT(!table.buildOrdered(counts, symbols, 2));
    // A stored block followed by a final fixed block containing "ABC".
    const uint8 mixed[] = { 0, 2, 0, 253, 255, 'a', 'b', 0x73, 0x74, 0x72, 0x06, 0, 0xaa };
    cBuffer encoded(mixed, sizeof(mixed));
    cSmartPtr<basicIO> source(new cMemoryStream(encoded));
    cInflateStream stream(source, 5);
    uint8 output[71];
    EXPECT(!stream.read(output, 0) && !source->getPointer());
    EXPECT(!stream.isEOS() && !stream.isEOS() && !stream.getPointer());
    EXPECT(stream.read(output, 1) == 1 && output[0] == 'a');
    EXPECT(source->getPointer() == 6);
    stream.seek(2, basicInput::IO_SEEK_CUR);
    EXPECT(stream.getPointer() == 3 && stream.read(output, 71) == 2);
    EXPECT(output[0] == 'B' && output[1] == 'C' && stream.isEOS());
    EXPECT(stream.read(output, 1) == 0 && source->read(output, 1) == 1 && output[0] == 0xaa);
    cBuffer result;
    result.append((uint8)'!');
    EXPECT(cInflate::decode(result, mixed, sizeof(mixed), 6) == sizeof(mixed)-1);
    EXPECT(result.getSize() == 6 && result[0] == '!' && result[5] == 'C');

    // Dynamic codes for 14000 repetitions of "abcde" cross the history ring twice.
    const uint8 repeated[] = {
        0xed, 0xc4, 0x39, 0x01, 0x00, 0x00, 0x08, 0x04, 0xa0, 0xac, 0xe7, 0xd3,
        0xbf, 0x82, 0x25, 0x1c, 0x61, 0x20, 0xd5, 0xb3, 0x91, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92,
        0x24, 0x49, 0x9f, 0x1d,
        0xbb
    };
    cBuffer compressed(repeated, sizeof(repeated));
    cSmartPtr<basicIO> member(new cMemoryStream(compressed));
    cInflateStream dynamic(member, 70000);
    uint total = 0;
    while (!dynamic.isEOS())
    {
        uint count = dynamic.read(output, (total % 71) + 1);
        EXPECT(count);
        for (uint i = 0; i < count; ++i) EXPECT(output[i] == "abcde"[(total+i) % 5]);
        total += count;
    }
    EXPECT(total == 70000 && member->getPointer() == sizeof(repeated)-1);
    for (uint test = 0; test < 4; ++test)
    {
        bool rejected = false;
        XSTL_TRY
        {
            cBuffer input(mixed, test == 0 ? 10 : sizeof(mixed));
            cSmartPtr<basicIO> bad(new cMemoryStream(input));
            cInflateStream bounded(bad, test == 1 ? 4 : 5);
            if (test == 2) { bounded.read(output, 1); bounded.write(output, 1); }
            else if (test == 3) bounded.seek(-1, basicInput::IO_SEEK_CUR);
            else bounded.read(output, 71);
        }
        XSTL_CATCH(cException&)
        {
            rejected = true;
        }
        EXPECT(rejected);
    }
    cSmartPtr<basicIO> sink(new cShortSink());
    {
        cInflateStream encoder(sink, 70000);
        for (uint i = 0; i < 14000; ++i)
        {
            EXPECT(encoder.write("abcde", 5) == 5);
            if (i == 1000) encoder.flush();
        }
        EXPECT(encoder.getPointer() == 70000);
        encoder.finish();
        uint size = sink->length();
        encoder.finish();
        EXPECT(sink->length() == size && size < 1000);
        bool rejected = false;
        XSTL_TRY { encoder.write("x", 1); }
        XSTL_CATCH(cException&) { rejected = true; }
        EXPECT(rejected);
    }
    sink->seek(0, basicInput::IO_SEEK_SET);
    cInflateStream roundTrip(sink, 70000);
    for (uint i = 0; i < 14000; ++i)
    {
        EXPECT(roundTrip.read(output, 5) == 5);
        for (uint j = 0; j < 5; ++j) EXPECT(output[j] == "abcde"[j]);
    }
    EXPECT(roundTrip.isEOS() && sink->isEOS());

    cSmartPtr<basicIO> empty(new cMemoryStream());
    cInflateStream blank(empty, 0);
    blank.finish();
    EXPECT(empty->length() == 2 && blank.isEOS());
    empty->seek(0, basicInput::IO_SEEK_SET);
    cInflateStream zero(empty, 0);
    EXPECT(zero.isEOS());

    cSmartPtr<basicIO> limited(new cMemoryStream());
    {
        cInflateStream small(limited, 3);
        EXPECT(small.write("abc", 3) == 3);
        bool over = false;
        XSTL_TRY { small.write("d", 1); }
        XSTL_CATCH(cException&) { over = true; }
        EXPECT(over && small.getPointer() == 3);
        bool mixedMode = false;
        XSTL_TRY { small.read(output, 1); }
        XSTL_CATCH(cException&) { mixedMode = true; }
        EXPECT(mixedMode);
    }
    limited->seek(0, basicInput::IO_SEEK_SET);
    cInflateStream saved(limited, 3);
    EXPECT(saved.read(output, 3) == 3 && output[2] == 'c' && saved.isEOS());

    cShortSink* blocked = new cShortSink();
    cSmartPtr<basicIO> failed(blocked);
    blocked->stalled = true;
    {
        cInflateStream writer(failed, 1);
        writer.write("a", 1);
        bool error = false;
        XSTL_TRY { writer.finish(); }
        XSTL_CATCH(cException&) { error = true; }
        EXPECT(error);
        blocked->stalled = false;
    }
    EXPECT(!failed->length());
    return 0;
}
