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

#ifndef __TBA_STL_OS_THREADLOCALPOINTER_H
#define __TBA_STL_OS_THREADLOCALPOINTER_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file threadLocalPointer.h
 * @brief A thread-local void* slot (POSIX thread-specific data on Unix,
 *    TLS indexes on Windows).
 *
 * @author Elad Raz
 */
#include "xStl/types.h"
#include "xStl/os/osdef.h"

/**
 * @brief A void* that every thread sees as its own value.
 *
 * @details A new thread starts with NULL. The key is created by the
 *    constructor and deleted by the destructor, so the slots of other threads
 *    are not reclaimed until they set and end. Not copyable.
 *
 *    Not async-signal-safe: get() and set() must not be called from a signal
 *    handler.
 */
class cThreadLocalPointer
{
public:
    /**
     * @brief Create the key.
     *
     * @throws cException if the system has no key left.
     */
    cThreadLocalPointer();

    /// Delete the key. Only the calling thread's slot is cleared by this.
    ~cThreadLocalPointer();

    /// The value of the calling thread (NULL if it was never set).
    void* get() const;

    /**
     * @brief Set the value of the calling thread.
     *
     * @return 0 on success, or -errno.
     */
    int32 set(void* value);

private:
    cOSDef::tlsHandle m_key;  ///< The key (POSIX) or the TLS index (Win32).

    // Not copyable
    cThreadLocalPointer(const cThreadLocalPointer&);
    cThreadLocalPointer& operator=(const cThreadLocalPointer&);
};

/** @} */
#endif // __TBA_STL_OS_THREADLOCALPOINTER_H
