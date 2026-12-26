/*
 * Copyright (c) 2008-2016, Integrity Project Ltd. All rights reserved.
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

#include "xStl/xStlPrecompiled.h"
/*
 * cachestream.cpp
 *
 * Implementation file.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/data/array.h"
#include "xStl/data/smartptr.h"
#include "xStl/except/exception.h"
#include "xStl/except/assert.h"
#include "xStl/stream/basicIO.h"
#include "xStl/stream/filterStream.h"
#include "xStl/stream/cacheStream.h"

cCacheStream::cCacheStream(cSmartPtr<basicIO> stream,
                           unsigned int readCache  /* = DEFAULT_READ_CACHING */,
                           unsigned int writeCache /* = DEFAULT_WRITE_CACHING*/) :
    filterStream(stream),
    m_readCache(readCache),
    m_writeCache(writeCache)
{
    initSeek();

    m_readPosition = m_readUse = 0;
    m_writePosition = 0;
}

cCacheStream::~cCacheStream()
{
    flush();
}

void cCacheStream::drainWrites()
{
    if (m_writePosition > 0)
    {
        m_stream->pipeWrite(m_writeCache.getBuffer(), m_writePosition);
        m_writePosition = 0;
    }
}

void cCacheStream::rewindReads()
{
    // The read-ahead cache may still hold bytes the caller has not consumed.
    // Put the downstream pointer back so the next read continues there.
    const uint unread = m_readUse - m_readPosition;
    if ((unread > 0) && m_stream->canSeekBackward)
    {
        m_stream->seek(-(int)unread, basicInput::IO_SEEK_CUR);
        m_readPosition = 0;
        m_readUse = 0;
    }
}

void cCacheStream::flush()
{
    rewindReads();
    drainWrites();
    m_stream->flush();
}

uint cCacheStream::length() const
{
    return m_stream->length();
}

uint cCacheStream::getPointer() const
{
    uint pos = m_stream->getPointer();
    const uint unread = m_readUse - m_readPosition;
    if (pos >= unread)
    {
        pos -= unread;
    }
    return pos + m_writePosition;
}

void cCacheStream::seek(const int distance, const basicInput::seekMethod method)
{
    flush();
    m_stream->seek(distance, method);
}

bool cCacheStream::isEOS()
{
    if (m_readPosition < m_readUse)
    {
        return false;
    }
    return m_stream->isEOS();
}

uint cCacheStream::write(const void *buffer, const uint length)
{
    if (!length)
        return 0;
    if (m_readPosition < m_readUse)
        rewindReads();
    if (m_writePosition == m_writeCache.getSize())
        drainWrites();
    if (!m_writePosition && length >= m_writeCache.getSize())
        return m_stream->write(buffer, length);

    // Add the rest of the buffer
    unsigned int written = t_min(length, (uint)(m_writeCache.getSize() -
                                                m_writePosition));
    cOS::memcpy(m_writeCache.getBuffer() + m_writePosition, buffer, written);
    m_writePosition+= written;
    return written;
}

uint cCacheStream::read(void *buffer, const uint length)
{
    if (!length)
        return 0;
    if (m_writePosition && m_stream->canSeekBackward)
        drainWrites();
    // Read more data
    if (m_readPosition == m_readUse)
    {
        if (length >= m_readCache.getSize())
            return m_stream->read(buffer, length);
        // Try to fill up buffer
        m_readUse = m_stream->read(m_readCache.getBuffer(),
                                   m_readCache.getSize());
        m_readPosition = 0;
    }

    // Return back data
    unsigned int lread = t_min(length, (uint)(m_readUse - m_readPosition));
    cOS::memcpy(buffer, m_readCache.getBuffer() + m_readPosition, lread);

    m_readPosition+= lread;

    return lread;
}
