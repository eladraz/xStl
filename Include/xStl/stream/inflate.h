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

#ifndef __TBA_STL_STREAM_INFLATE_H
#define __TBA_STL_STREAM_INFLATE_H

/**
 * @addtogroup xstl_stream
 * @{
 */

/**
 * @file inflate.h
 * @brief Shared RFC 1951 reader for compressed data.
 * @author Elad Raz
 */

#include "xStl/types.h"
#include "xStl/data/array.h"
#include "xStl/stream/filterStream.h"

/** @brief Encode and decode bounded raw DEFLATE streams and compute CRC-32. */
class cInflate
{
public:
    /** @brief Optional periodic check for cancellation or a deadline.
     * @param context Caller-owned state passed unchanged to each check.
     * @throws cException To abort decoding or checksum calculation.
     */
    typedef void (*Check)(void* context);

    /** @brief Append a complete raw DEFLATE member using the stream writer's block encoder.
     * @param result Destination buffer. Existing bytes remain before the new member.
     * @param data Uncompressed input, or null for an empty member.
     * @param size Input size in bytes.
     * @param maxOutput Maximum total result size including any existing prefix.
     * @param check Optional cancellation or deadline check before each 32 KiB block.
     * @param context State passed to check.
     * @param window Maximum match distance in bytes, from 1 to 32768.
     * @return Number of input bytes consumed, equal to size on success.
     * @throws cException For invalid input, an invalid window or insufficient output space.
     *   Discard any partially appended member after an error.
     */
    static uint32 encode(cArray<uint8>& result, const uint8* data, uint32 size, uint32 maxOutput,
                         Check check = NULL, void* context = NULL, uint32 window = 32768);

    /** @brief Decode a raw DEFLATE stream into the end of a buffer.
     * @param result Output buffer receiving a new, independent stream.
     * @param data Encoded input bytes.
     * @param size Input size in bytes.
     * @param maxOutput Maximum total size of result, including existing bytes.
     * @param check Optional periodic progress check.
     * @param context State for check.
     * @param window Maximum back-reference distance in bytes, up to 32768.
     * @return Offset of the first unread input byte.
     * @throws cException EXCEPTION_FORMAT_ERROR for invalid data or EXCEPTION_OUT_OF_RANGE
     *    for excess output. On error the caller must discard any partial stream.
     */
    static uint32 decode(cArray<uint8>& result, const uint8* data, uint32 size, uint32 maxOutput,
                         Check check = NULL, void* context = NULL, uint32 window = 32768);

    /** @brief Compute the CRC-32 of a byte sequence.
     * @param data Input bytes.
     * @param size Number of input bytes.
     * @param check Optional periodic progress check.
     * @param context State for check.
     * @return CRC-32 checksum.
     */
    static uint32 crc32(const uint8* data, uint32 size, Check check = NULL, void* context = NULL);
};

/**
 * @brief Forward-only compression or decompression filter for one raw RFC 1951 member.
 * @details Reads only the bytes needed for the current code. The next byte after
 *   the final block remains available to the wrapper for a checksum or header.
 *   Use a separate filter for each direction. The first read, isEOS or write
 *   selects the direction. Write raw bytes, then call finish to complete the
 *   member and observe any downstream error. Discard the filter after errors.
 *   The lower stream must be blocking.
 */
class cInflateStream : public filterStream
{
public:
    /**
     * @brief Start a member at the current stream position.
     * @param stream Compressed source or destination retained for this filter's lifetime.
     * @param maxOutput Maximum uncompressed bytes to read or write.
     * @param window Maximum back-reference distance, from 1 to 32768.
     */
    cInflateStream(const cSmartPtr<basicIO>& stream, uint32 maxOutput, uint32 window = 32768);
    /** @brief Finish pending writes without throwing. Never drain input. */
    virtual ~cInflateStream();
    /** @brief Delegate integer byte order to the decorated stream. */
    filterStreamEndianImpl;

    /**
     * @brief Decode up to the requested number of bytes.
     * @param buffer Caller-owned destination.
     * @param length Destination capacity.
     * @return Bytes produced, zero at the end of a member.
     */
    virtual uint read(void* buffer, uint length);
    /**
     * @brief Compress bytes using bounded LZ77 matches and fixed or stored blocks.
     * @param buffer Uncompressed bytes to copy into the current block.
     * @param length Byte count, limited by the remaining uncompressed budget.
     * @return Number of bytes accepted.
     * @throws cException On mixed directions, a closed writer or a failed transfer.
     */
    virtual uint write(const void* buffer, uint length);
    /** @brief Publish all pending bytes without ending the member. */
    virtual void flush();
    /** @brief End a writable member, including an empty one, and flush the sink.
     * @details Repeated calls are harmless. Further writes are rejected.
     */
    void finish();
    /**
     * @brief Skip decoded bytes without seeking the compressed stream.
     * @param distance Nonnegative byte count.
     * @param method Only IO_SEEK_CUR is supported.
     */
    virtual void seek(int distance, basicInput::seekMethod method);
    /** @brief Inspect the next code, retaining any pending output.
     * @return True after the last block has ended.
     */
    virtual bool isEOS();
    /** @brief Reject requests for a length before decoding.
     * @return Never returns normally.
     */
    virtual uint length() const;
    /** @brief Report the uncompressed offset.
     * @return Number of uncompressed bytes read, skipped or accepted.
     */
    virtual uint getPointer() const;
    /** @brief Suggest a bounded read size.
     * @return Recommended number of bytes.
     */
    virtual uint getPipeReadBestRequest() const { return 4096; }

protected:
    /** @brief Advertise forward seeking and decoded position only. */
    virtual void initSeek();

private:
    friend class cInflate;
    struct cWriter;
    cWriter* m_writer; ///< Allocated only for compression.
    /** @brief Select compression and reject mixed or closed streams. */
    void beginWrite();
    struct cState;
    cState* m_state; ///< Resumable block and sliding window state.
    cInflateStream(const cInflateStream&);
    cInflateStream& operator=(const cInflateStream&);
};

/** @} */

#endif // __TBA_STL_STREAM_INFLATE_H
