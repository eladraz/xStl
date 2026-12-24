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

#include "xStl/xStlPrecompiled.h"
// For this file, the WIN32 or the _WIN32_WCE macro must be defined.
#if defined(WIN32) || defined(_WIN32_WCE)

#include <errno.h>

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/os/threadLocalPointer.h"

cThreadLocalPointer::cThreadLocalPointer()
{
    m_key = TlsAlloc();
    if (m_key == TLS_OUT_OF_INDEXES)
    {
        XSTL_THROW(cException, EXCEPTION_FAILED);
    }
}

cThreadLocalPointer::~cThreadLocalPointer()
{
    TlsFree(m_key);
}

void* cThreadLocalPointer::get() const
{
    // NULL is returned both for an unset slot and for an invalid index.
    return TlsGetValue(m_key);
}

int32 cThreadLocalPointer::set(void* value)
{
    return TlsSetValue(m_key, value) ? 0 : -ENOMEM;
}

#endif // WIN32 || _WIN32_WCE
