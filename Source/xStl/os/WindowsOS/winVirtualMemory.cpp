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
// For this files, the WIN32 or the _WIN32_WCE macro must be defined.
// Only Windows operating system or Windows CE can compile with this API
#if defined(WIN32) || defined(_WIN32_WCE)

/*
 * winVirtualMemory.cpp
 *
 * Windows implementation of cVirtualMemory, based on VirtualAlloc and
 * VirtualProtect.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/data/string.h"
#include "xStl/os/os.h"
#include "xStl/os/osdef.h"
#include "xStl/data/char.h"
#include "xStl/os/virtualMemory.h"

#include <windows.h>

// VirtualAlloc places a region at a multiple of the allocation granularity,
// which is 64 KiB on every Windows version this library supports.
static const uint64 g_allocationGranularity = 64 * 1024;

// Validates a requested size and rounds it up to a page multiple. Throws for
// zero and for a size that would overflow when rounded.
static uint64 roundSize(uint64 size)
{
    const uint64 pageSize = cVirtualMemory::getPageSize();
    if (size == 0 || size > ((uint64)-1) - (pageSize - 1))
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    return ((size + pageSize - 1) / pageSize) * pageSize;
}


cVirtualMemory::cVirtualMemory(uint64 size) :
    m_base(NULL),
    m_size(0),
    m_code(false),
    m_threadSwitched(false)
{
    const uint64 rounded = roundSize(size);

    // Committed pages are zero-filled and backed by physical memory on first
    // touch, so the reservation itself is cheap.
    LPVOID mem = VirtualAlloc(NULL,
                              (SIZE_T)rounded,
                              MEM_RESERVE | MEM_COMMIT,
                              PAGE_READWRITE);
    if (mem == NULL)
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }

    m_base = (uint8*)mem;
    m_size = rounded;
}

cVirtualMemory::cVirtualMemory(uint8* base, uint64 size) :
    m_base(base),
    m_size(size),
    m_code(false),
    m_threadSwitched(false)
{
}

cVirtualMemory::~cVirtualMemory()
{
    // MEM_RELEASE requires the base address of the whole reservation and a
    // size of zero.
    if (m_base != NULL)
        VirtualFree(m_base, 0, MEM_RELEASE);
}

cVirtualMemory* cVirtualMemory::reserveCode(uint64 size)
{
    // Windows has no per-thread write switch: a code region is a plain
    // read-write region, sealed with protectExecute() by endCodeWrite()
    cVirtualMemory* code = new cVirtualMemory(size);
    code->m_code = true;
    return code;
}

cVirtualMemory* cVirtualMemory::reserveAt(uint64 address, uint64 size)
{
    const uint64 pageSize = getPageSize();
    const uint64 rounded = roundSize(size);

    if ((address % pageSize) != 0)
    {
        XSTL_THROW(cException, EXCEPTION_FAILED);
    }
    // A page-aligned address that is not on a 64 KiB boundary is refused here,
    // rather than letting VirtualAlloc return NULL for it.
    if ((address % g_allocationGranularity) != 0)
    {
        XSTL_THROW(cException, EXCEPTION_FAILED);
    }
    if ((SIZE_T)address != address || rounded > ((uint64)-1) - address)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }

    // VirtualAlloc returns NULL when the range is taken. The result is still
    // compared with the request, and a region that landed elsewhere is freed.
    LPVOID requested = (LPVOID)(SIZE_T)address;
    LPVOID mem = VirtualAlloc(requested,
                              (SIZE_T)rounded,
                              MEM_RESERVE | MEM_COMMIT,
                              PAGE_READWRITE);
    if (mem == NULL)
        return NULL;
    if (mem != requested)
    {
        VirtualFree(mem, 0, MEM_RELEASE);
        return NULL;
    }

    return new cVirtualMemory((uint8*)mem, rounded);
}

uint8* cVirtualMemory::getBase() const
{
    return m_base;
}

uint64 cVirtualMemory::getSize() const
{
    return m_size;
}

void cVirtualMemory::protectNoAccess(uint64 offset, uint64 length)
{
    const uint64 pageSize = getPageSize();

    // Page-aligned, non-empty, and entirely inside the region
    if ((offset % pageSize) != 0 || (length % pageSize) != 0 || length == 0)
    {
        XSTL_THROW(cException, EXCEPTION_FAILED);
    }
    if (offset > m_size || length > m_size - offset)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }

    DWORD oldProtect = 0;
    if (!VirtualProtect(m_base + offset, (SIZE_T)length, PAGE_NOACCESS, &oldProtect))
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
}

void cVirtualMemory::protect(uint64 offset, uint64 length, bool read, bool write)
{
    checkRange(offset, length);

    // Execute is never granted here; protectExecute() is the only way to make
    // a range executable. Write implies read.
    DWORD newProtect = PAGE_NOACCESS;
    if (write)
        newProtect = PAGE_READWRITE;
    else if (read)
        newProtect = PAGE_READONLY;

    DWORD oldProtect = 0;
    if (!VirtualProtect(m_base + offset, (SIZE_T)length, newProtect, &oldProtect))
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
}

void cVirtualMemory::protectExecute(uint64 offset, uint64 length)
{
    checkRange(offset, length);

    // Read and execute, never write: the range is never writable and executable
    DWORD oldProtect = 0;
    if (!VirtualProtect(m_base + offset, (SIZE_T)length, PAGE_EXECUTE_READ, &oldProtect))
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
    // The code was written as data, so flush it from the instruction cache
    // before any thread runs it.
    flushInstructionCache(m_base + offset, length);
}

void cVirtualMemory::beginCodeWrite(uint64 offset, uint64 length)
{
    // No per-thread switch on Windows: the range is writable for every thread
    protect(offset, length, true, true);
}

void cVirtualMemory::endCodeWrite(uint64 offset, uint64 length)
{
    // protectExecute() also flushes the instruction cache of the range
    protectExecute(offset, length);
}

void cVirtualMemory::flushInstructionCache(const void* start, uint64 length)
{
    // Also succeeds on x86, where the instruction cache is coherent and the
    // flush does nothing
    if (!FlushInstructionCache(GetCurrentProcess(), start, (SIZE_T)length))
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
}

int cVirtualMemory::mapFile(uint64 offset,
                            uint64 length,
                            int fd,
                            uint64 fileOffset,
                            bool shared,
                            bool read,
                            bool write)
{
    // File-backed MAP_FIXED mappings exist only on UNIX
    checkRange(offset, length);
    XSTL_THROW(cException, XSTL_STRING("mapFile is not supported on Windows"));
}

void cVirtualMemory::mapShared(uint64 offset, uint64 length)
{
    // Shared anonymous mappings across fork() exist only on UNIX
    checkRange(offset, length);
    XSTL_THROW(cException, XSTL_STRING("mapShared is not supported on Windows"));
}

void cVirtualMemory::resetPrivate(uint64 offset, uint64 length)
{
    // Only UNIX has the shared mapping that this call undoes
    checkRange(offset, length);
    XSTL_THROW(cException, XSTL_STRING("resetPrivate is not supported on Windows"));
}

uint64 cVirtualMemory::getPageSize()
{
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return (uint64)info.dwPageSize;
}

#endif // WIN32
