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
 * @file inflate.cpp
 * @brief Decode bounded DEFLATE streams.
 * @author Elad Raz
 */

#include "xStl/xStlPrecompiled.h"
#include "xStl/stream/inflate.h"
#include "xStl/stream/huffman.h"

/** @brief Hold one member's bit position, active codes and bounded history. */
struct cInflateStream::cState
{
    basicIO* stream;
    const uint8* data;
    uint32 inputSize, input = 0, bits = 0, available = 0;
    uint32 limit, produced = 0, window;
    cInflate::Check check;
    void* context;
    cArray<uint8> history;
    cHuffman literals, distances;
    bool reading = false;
    bool finalBlock = false, coded = false, stored = false;
    uint32 pending = 0, distance = 0;
    uint8 literal = 0;

    /** @brief Bind either a borrowed range or a blocking stream to a new member. */
    cState(basicIO* source, const uint8* bytes, uint32 size, uint32 maximum,
           uint32 span, cInflate::Check progress = NULL, void* owner = NULL) :
        stream(source), data(bytes), inputSize(size), limit(maximum), window(span),
        check(progress), context(owner), history(32768) {}

    /** @brief Reject malformed codes or truncated input. */
    static void fail() { XSTL_THROW(cException, EXCEPTION_FORMAT_ERROR); }
    /** @brief Consume one byte without reading ahead into the wrapper. */
    uint8 nextByte();
    /** @brief Read a least-significant-first field. */
    uint32 getBits(uint32 n);
    /** @brief Supply one code bit in transmission order. */
    int readHuffmanBit() { return (int)getBits(1); }
    /** @brief Validate a symbol from the active alphabet. */
    uint32 decodeSymbol(const cHuffman& h);
    /** @brief Parse the next token or find the final end-of-block code. */
    bool prepare();
    /** @brief Resume a literal, stored block or overlapping match. */
    uint8 take();
    /** @brief Construct the dynamic literal and distance alphabets. */
    void readDynamicCodes(cHuffman& lit, cHuffman& dist);
    /** @brief Construct the fixed literal and distance alphabets. */
    static void fixedCodes(cHuffman& lit, cHuffman& dist);
};

static const uint16 kLengthBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8 kLengthExtra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16 kDistBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                      257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                      8193, 12289, 16385, 24577 };
static const uint8 kDistExtra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                      7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
static const uint8 kCodeLengthOrder[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2,
                                            14, 1, 15 };

/** @brief Compress one bounded block at a time using the filter's history buffer. */
struct cInflateStream::cWriter
{
    // A literal needs at most nine bits. A match needs at most nine per
    // replaced byte. Reserve extra space for block framing and alignment.
    uint8 encoded[32768 * 9 / 8 + 16];
    uint16 recent[8192]; ///< Most recent three-byte prefix position plus one.
    uint count = 0, size = 0, bits = 0, available = 0;
    bool finished = false, failed = false;

    /** @brief Append a little-endian field and drain complete bytes. */
    void put(uint value, uint width)
    {
        bits |= value << available;
        available += width;
        while (available >= 8)
        {
            encoded[size++] = (uint8)bits;
            bits >>= 8;
            available -= 8;
        }
    }

    /** @brief Transmit a canonical Huffman code most significant bit first. */
    void code(uint value, uint width)
    {
        uint reversed = 0;
        for (uint i = 0; i < width; ++i)
        {
            reversed = (reversed << 1) | (value & 1);
            value >>= 1;
        }
        put(reversed, width);
    }

    /** @brief Encode one symbol from the RFC 1951 fixed literal/length alphabet. */
    void symbol(uint value)
    {
        if (value < 144) code(48 + value, 8);
        else if (value < 256) code(400 + value - 144, 9);
        else if (value < 280) code(value - 256, 7);
        else code(192 + value - 280, 8);
    }

    /** @brief Emit a length and distance with their extra low-order bits. */
    void match(uint length, uint distance)
    {
        uint i = 0;
        while (i < 28 && kLengthBase[i+1] <= length) ++i;
        symbol(257 + i);
        put(length - kLengthBase[i], kLengthExtra[i]);
        i = 0;
        while (i < 29 && kDistBase[i+1] <= distance) ++i;
        code(i, 5);
        put(distance - kDistBase[i], kDistExtra[i]);
    }

    /** @brief Align a stored block header and write its length and complement. */
    void stored(uint length, bool last)
    {
        put(last ? 1 : 0, 3);
        if (available) put(0, 8-available);
        put(length, 16);
        put(length ^ 0xffff, 16);
    }

    /** @brief Try one prior candidate per prefix, including overlapping matches. */
    void encode(const uint8* data, uint32 window, bool last)
    {
        size = bits = available = 0;
        for (uint i = 0; i < 8192; ++i) recent[i] = 0;
        put(last ? 3 : 2, 3);
        for (uint pos = 0; pos < count; )
        {
            uint length = 0, distance = 0;
            if (count - pos >= 3)
            {
                uint key = ((uint)data[pos] * 251 + data[pos+1]) * 251 + data[pos+2];
                uint16& slot = recent[key & 8191];
                if (slot)
                {
                    uint from = slot - 1;
                    distance = pos - from;
                    if (distance <= window)
                        while (length < 258 && pos + length < count &&
                               data[from + length] == data[pos + length]) ++length;
                }
                slot = (uint16)(pos + 1);
            }
            if (length < 3) symbol(data[pos++]);
            else
            {
                match(length, distance);
                pos += length;
            }
        }
        symbol(256);
        if (!last) stored(0, false);
        else if (available) put(0, 8-available);
    }

    /** @brief Prepare one byte-aligned block for either a stream or a buffer. */
    void pack(const uint8* data, uint32 window, bool last)
    {
        encode(data, window, last);
        if (size >= count + 5)
        {
            size = 0;
            stored(count, last);
            cOS::memcpy(encoded + size, data, count);
            size += count;
        }
    }

    /** @brief Publish the smaller representation. Never retry a partially written block. */
    void send(cState& state, bool last)
    {
        if (failed) XSTL_THROW(cException, EXCEPTION_WRITE_ERROR);
        if (finished || (!count && !last)) return;
        failed = true;
        pack(state.history.getBuffer(), state.window, last);
        state.stream->pipeWrite(encoded, size);
        count = 0;
        finished = last;
        failed = false;
    }
};

uint8 cInflateStream::cState::nextByte()
{
    if (input >= inputSize) fail();
    if (check && !(input & 4095)) check(context);
    uint8 value;
    if (stream)
    {
        if (stream->read(&value, 1) != 1) fail();
    }
    else value = data[input];
    ++input;
    return value;
}

uint32 cInflateStream::cState::getBits(uint32 n)
{
    while (available < n)
    {
        bits |= (uint32)nextByte() << available;
        available += 8;
    }
    uint32 value = bits & ((1u << n) - 1);
    bits >>= n;
    available -= n;
    return value;
}

uint32 cInflateStream::cState::decodeSymbol(const cHuffman& h)
{
    int value = h.decode(*this);
    if (value < 0) fail();
    return (uint32)value;
}

bool cInflateStream::cState::prepare()
{
    while (!pending)
    {
        if (!coded)
        {
            if (finalBlock) return false;
            finalBlock = getBits(1) != 0;
            uint32 type = getBits(2);
            stored = type == 0;
            if (stored)
            {
                bits = available = 0;
                uint32 length = getBits(16);
                if (getBits(16) != (length ^ 0xffff)) fail();
                pending = length;
                continue;
            }
            if (type == 1) fixedCodes(literals, distances);
            else if (type == 2) readDynamicCodes(literals, distances);
            else fail();
            coded = true;
        }
        uint32 symbol = decodeSymbol(literals);
        if (symbol == 256)
        {
            coded = false;
            continue;
        }
        if (symbol < 256)
        {
            literal = (uint8)symbol;
            distance = 0;
            pending = 1;
            continue;
        }
        symbol -= 257;
        if (symbol >= 29) fail();
        uint32 length = kLengthBase[symbol] + getBits(kLengthExtra[symbol]);
        uint32 code = decodeSymbol(distances);
        if (code >= 30) fail();
        distance = kDistBase[code] + getBits(kDistExtra[code]);
        if (distance > window || distance > produced) fail();
        pending = length;
    }
    if (produced >= limit) XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    return true;
}

uint8 cInflateStream::cState::take()
{
    if (check && !(produced & 4095)) check(context);
    uint8 value = stored ? nextByte() : distance ? history[(produced-distance) & 32767] : literal;
    history[produced & 32767] = value;
    ++produced;
    --pending;
    return value;
}

// The code lengths of a dynamic block (symbols 16, 17, 18 repeat or zero-fill).
void cInflateStream::cState::readDynamicCodes(cHuffman& lit, cHuffman& dist)
{
    uint32 nlen = getBits(5) + 257;
    uint32 ndist = getBits(5) + 1;
    uint32 ncode = getBits(4) + 4;
    if (nlen > 286 || ndist > 30)
        fail();

    uint8 lengths[320];
    for (uint32 i = 0; i < 19; i++)
        lengths[i] = 0;
    for (uint32 i = 0; i < ncode; i++)
        lengths[kCodeLengthOrder[i]] = (uint8)getBits(3);
    cHuffman codes;
    if (!codes.build(lengths, 19))
        fail();

    uint32 index = 0;
    uint32 total = nlen + ndist;
    while (index < total)
    {
        uint32 symbol = decodeSymbol(codes);
        if (symbol < 16)
        {
            lengths[index++] = (uint8)symbol;
            continue;
        }
        uint8 value = 0;
        uint32 repeat;
        if (symbol == 16)
        {
            if (index == 0)
                fail();
            value = lengths[index - 1];
            repeat = 3 + getBits(2);
        }
        else if (symbol == 17)
        {
            repeat = 3 + getBits(3);
        }
        else
        {
            repeat = 11 + getBits(7);
        }
        if (index + repeat > total)
            fail();
        while (repeat-- > 0)
            lengths[index++] = value;
    }
    if (lengths[256] == 0)
        fail();

    // An incomplete literal or distance alphabet may have a single one-bit code.
    if (!lit.build(lengths, nlen, cHuffman::SINGLE_BIT))
        fail();
    if (!dist.build(lengths + nlen, ndist, cHuffman::ALLOW_EMPTY))
        fail();
}

// The fixed Huffman codes of block type 1.
void cInflateStream::cState::fixedCodes(cHuffman& lit, cHuffman& dist)
{
    uint8 lengths[320];
    uint32 i = 0;
    for (; i < 144; i++)
        lengths[i] = 8;
    for (; i < 256; i++)
        lengths[i] = 9;
    for (; i < 280; i++)
        lengths[i] = 7;
    for (; i < 288; i++)
        lengths[i] = 8;
    lit.build(lengths, 288);
    for (i = 0; i < 32; i++)
        lengths[i] = 5;
    dist.build(lengths, 32);
}

// CRC-32 (polynomial 0xEDB88320) of a buffer.
uint32 cInflate::crc32(const uint8* data, uint32 size, Check check, void* context)
{
    uint32 crc = 0xFFFFFFFF;
    for (uint32 i = 0; i < size; i++)
    {
        if (check && !(i & 4095)) check(context);
        crc ^= data[i];
        for (uint32 bit = 0; bit < 8; bit++)
            crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320 : (crc >> 1);
    }
    return ~crc;
}

uint32 cInflate::encode(cArray<uint8>& result, const uint8* data, uint32 size, uint32 maxOutput,
                        Check check, void* context, uint32 window)
{
    if (result.getSize() > maxOutput || !window || window > 32768)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    if (!data && size) XSTL_THROW(cException, EXCEPTION_FORMAT_ERROR);

    // Appending an early block can relocate the source of a later block.
    if (size && result.getSize() && data >= result.getBuffer() &&
        data < result.getBuffer() + result.getSize())
    {
        if (size > (uint32)(result.getBuffer() + result.getSize() - data))
            XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
        cBuffer copy(data, size);
        return encode(result, copy.getBuffer(), size, maxOutput, check, context, window);
    }

    cSmartPtr<cInflateStream::cWriter> writer(new cInflateStream::cWriter());
    uint32 offset = 0;
    do
    {
        if (check) check(context);
        uint32 remaining = size - offset;
        writer->count = remaining > 32768 ? 32768 : remaining;
        writer->pack(size ? data + offset : NULL, window, remaining <= 32768);
        if (writer->size > maxOutput - result.getSize())
            XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
        result.insert(result.getSize(), writer->encoded, writer->size);
        offset += writer->count;
    } while (offset < size);
    return offset;
}

uint32 cInflate::decode(cArray<uint8>& result, const uint8* data, uint32 size, uint32 maxOutput,
                        Check check, void* context, uint32 window)
{
    if (result.getSize() > maxOutput || !window || window > 32768)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    if (!data && size) XSTL_THROW(cException, EXCEPTION_FORMAT_ERROR);
    cInflateStream::cState state(NULL, data, size, maxOutput - result.getSize(), window, check, context);
    while (state.prepare()) result.append(state.take());
    return state.input;
}

cInflateStream::cInflateStream(const cSmartPtr<basicIO>& stream, uint32 maxOutput, uint32 window) :
    filterStream(stream), m_writer(NULL), m_state(NULL)
{
    if (stream.isEmpty() || !window || window > 32768)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    m_state = new cState(m_stream.getPointer(), NULL, 0xffffffffu, maxOutput, window);
    initSeek();
}

cInflateStream::~cInflateStream()
{
    if (m_writer && !m_writer->finished && !m_writer->failed)
    {
        XSTL_TRY { finish(); }
        XSTL_CATCH_ALL {}
    }
    delete m_writer;
    delete m_state;
}

void cInflateStream::initSeek()
{
    canLength = canSeekFromBegin = canSeekFromEnd = canSeekBackward = false;
    canSeekForward = canGetPointer = true;
}

uint cInflateStream::read(void* buffer, uint length)
{
    if (m_writer) XSTL_THROW(cException, EXCEPTION_READ_ERROR);
    m_state->reading = true;
    uint8* bytes = (uint8*)buffer;
    uint count = 0;
    while (count < length && m_state->prepare()) bytes[count++] = m_state->take();
    return count;
}

void cInflateStream::beginWrite()
{
    if (m_state->reading || (m_writer && (m_writer->finished || m_writer->failed)))
        XSTL_THROW(cException, EXCEPTION_WRITE_ERROR);
    if (!m_writer)
    {
        m_writer = new cWriter();
        canSeekForward = false;
    }
}

uint cInflateStream::write(const void* buffer, uint length)
{
    beginWrite();
    if (length > m_state->limit - m_state->produced)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    const uint8* data = (const uint8*)buffer;
    for (uint i = 0; i < length; ++i)
    {
        if (m_writer->count == 32768) m_writer->send(*m_state, false);
        m_state->history[m_writer->count++] = data[i];
        ++m_state->produced;
    }
    return length;
}

void cInflateStream::flush()
{
    if (m_writer) m_writer->send(*m_state, false);
    m_stream->flush();
}

void cInflateStream::finish()
{
    if (m_writer && m_writer->finished) return;
    beginWrite();
    m_writer->send(*m_state, true);
    m_stream->flush();
}

bool cInflateStream::isEOS()
{
    if (m_writer) return m_writer->finished;
    m_state->reading = true;
    return !m_state->prepare();
}

uint cInflateStream::getPointer() const
{
    return m_state->produced;
}

uint cInflateStream::length() const
{
    XSTL_THROW(cException, EXCEPTION_SEEK_ERROR);
}

void cInflateStream::seek(int distance, basicInput::seekMethod method)
{
    if (m_writer || distance < 0 || method != IO_SEEK_CUR) XSTL_THROW(cException, EXCEPTION_SEEK_ERROR);
    uint8 bytes[512];
    while (distance)
    {
        uint count = read(bytes, distance > 512 ? 512 : (uint)distance);
        if (!count) XSTL_THROW(cException, EXCEPTION_SEEK_ERROR);
        distance -= (int)count;
    }
}
