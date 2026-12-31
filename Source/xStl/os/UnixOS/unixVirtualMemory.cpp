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

/*
 * unixVirtualMemory.cpp
 *
 * UNIX implementation of cVirtualMemory, based on mmap/mprotect.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
// System headers come first: xStl/types.h defines the 'uint' macro, which
// breaks the system headers that are included after it.
#include <errno.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <unistd.h>
#if defined(__riscv) && defined(__linux__)
    #include <sys/syscall.h>
#endif
#if defined(__APPLE__)
    #include <pthread.h>
    #include <libkern/OSCacheControl.h>
#endif

#include "xStl/types.h"
#include "xStl/except/exception.h"
#include "xStl/data/string.h"
#include "xStl/os/os.h"
#include "xStl/os/virtualMemory.h"

#ifndef MAP_NORESERVE
    // Not every UNIX has the flag. Without it the kernel may reserve swap
    // space for the whole mapping, which only matters for huge mappings.
    #define MAP_NORESERVE 0
#endif

#ifndef MAP_ANONYMOUS
    #define MAP_ANONYMOUS MAP_ANON
#endif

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

    // Anonymous mappings are zero-filled, and their pages are only backed by
    // physical memory once they are touched.
    void* mem = mmap(NULL,
                     (size_t)rounded,
                     PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE,
                     -1,
                     0);
    if (mem == MAP_FAILED)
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
    if (m_base != NULL)
        munmap(m_base, (size_t)m_size);
}

cVirtualMemory* cVirtualMemory::reserveCode(uint64 size)
{
#if defined(__APPLE__) && defined(__aarch64__)
    // MAP_JIT allows a read-write-execute mapping whose write access is
    // switched per thread by pthread_jit_write_protect_np()
    const uint64 rounded = roundSize(size);
    void* mem = mmap(NULL,
                     (size_t)rounded,
                     PROT_READ | PROT_WRITE | PROT_EXEC,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT | MAP_NORESERVE,
                     -1,
                     0);
    if (mem != MAP_FAILED)
    {
        cVirtualMemory* code = new cVirtualMemory((uint8*)mem, rounded);
        code->m_code = true;
        code->m_threadSwitched = true;
        return code;
    }
    // MAP_JIT refused (hardened runtime without the allow-jit entitlement):
    // the plain read-write region below is written and sealed with W^X
#endif
    cVirtualMemory* plain = new cVirtualMemory(size);
    plain->m_code = true;
    return plain;
}

cVirtualMemory* cVirtualMemory::reserveAt(uint64 address, uint64 size)
{
    const uint64 pageSize = getPageSize();
    const uint64 rounded = roundSize(size);

    if ((address % pageSize) != 0)
    {
        XSTL_THROW(cException, EXCEPTION_FAILED);
    }
    if ((size_t)address != address || rounded > ((uint64)-1) - address)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }

    // MAP_FIXED_NOREPLACE fails with EEXIST when the range is taken. Kernels
    // without the flag treat the address as a hint, so the result is compared
    // with the request in every case.
    int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;
#if defined(MAP_FIXED_NOREPLACE)
    flags |= MAP_FIXED_NOREPLACE;
#endif
    void* requested = (void*)(size_t)address;
    void* mem = mmap(requested,
                     (size_t)rounded,
                     PROT_READ | PROT_WRITE,
                     flags,
                     -1,
                     0);
    if (mem == MAP_FAILED)
        return NULL;
    if (mem != requested)
    {
        // The range was taken and the kernel placed the mapping elsewhere
        munmap(mem, (size_t)rounded);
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
    checkRange(offset, length);

    if (mprotect(m_base + offset, (size_t)length, PROT_NONE) != 0)
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
}

// Map the rw request onto host protection flags. Execute is never granted
// here; protectExecute() is the only way to make a range executable.
// PROT_WRITE implies PROT_READ, which the host requires for writable pages.
static int getHostProtection(bool read, bool write)
{
    if (write)
        return PROT_READ | PROT_WRITE;
    if (read)
        return PROT_READ;
    return PROT_NONE;
}

void cVirtualMemory::protect(uint64 offset, uint64 length, bool read, bool write)
{
    checkRange(offset, length);

    if (mprotect(m_base + offset, (size_t)length, getHostProtection(read, write)) != 0)
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
}

// macOS hardened runtime: a process with the runtime enabled may change a
// mapping from read-write to executable only when the mapping was created with
// MAP_JIT (and the allow-jit entitlement is granted). reserve() and
// reserveAt() do not pass MAP_JIT, so protectExecute() fails there and throws.
// Generated code on Apple arm64 is written in a reserveCode() region instead.
void cVirtualMemory::protectExecute(uint64 offset, uint64 length)
{
    checkRange(offset, length);

    // Read and execute, never write: the range is never writable and executable
    if (mprotect(m_base + offset, (size_t)length, PROT_READ | PROT_EXEC) != 0)
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
    // Code written as data must be flushed from the instruction cache before it runs
    flushInstructionCache(m_base + offset, length);
}

void cVirtualMemory::beginCodeWrite(uint64 offset, uint64 length)
{
    checkRange(offset, length);
#if defined(__APPLE__) && defined(__aarch64__)
    if (m_threadSwitched)
    {
        // Per-thread switch: only this thread may write the MAP_JIT region now
        pthread_jit_write_protect_np(0);
        return;
    }
#endif
    protect(offset, length, true, true);
}

void cVirtualMemory::endCodeWrite(uint64 offset, uint64 length)
{
    checkRange(offset, length);
#if defined(__APPLE__) && defined(__aarch64__)
    if (m_threadSwitched)
    {
        pthread_jit_write_protect_np(1);
        flushInstructionCache(m_base + offset, length);
        return;
    }
#endif
    // protectExecute() also flushes the instruction cache of the range
    protectExecute(offset, length);
}

void cVirtualMemory::flushInstructionCache(const void* start, uint64 length)
{
#if defined(__APPLE__)
    sys_icache_invalidate((void*)start, (size_t)length);
#elif defined(__riscv) && defined(__linux__)
#if !defined(SYS_riscv_flush_icache)
#error "riscv needs SYS_riscv_flush_icache to flush the instruction caches"
#endif
    // Flags 0 flush the instruction cache of every hart: the kernel flushes
    // the harts that run this address space now and the other harts when they
    // next run it. A fence.i on the writing hart alone leaves them stale. The
    // system call is used directly: the compiler builtin is a no-op with
    // clang and libgcc, and musl does not declare __riscv_flush_icache.
    if (syscall(SYS_riscv_flush_icache, (long)start,
                (long)((const char*)start + length), 0L) != 0)
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
#elif defined(__GNUC__) && (defined(__aarch64__) || defined(__arm__))
    __builtin___clear_cache((char*)start, (char*)start + length);
#else
    // x86 keeps the instruction cache coherent with data writes
    (void)start;
    (void)length;
#endif
}

int cVirtualMemory::mapFile(uint64 offset,
                            uint64 length,
                            int fd,
                            uint64 fileOffset,
                            bool shared,
                            bool read,
                            bool write)
{
    checkRange(offset, length);

    // MAP_FIXED replaces the reserved pages in place. The file pages are
    // mapped on the host, so the range shows the file bytes directly.
    void* mem = mmap(m_base + offset,
                     (size_t)length,
                     getHostProtection(read, write),
                     MAP_FIXED | (shared ? MAP_SHARED : MAP_PRIVATE),
                     fd,
                     (off_t)fileOffset);
    if (mem == MAP_FAILED)
    {
        // Report the host error to the caller instead of throwing
        return -errno;
    }
    return 0;
}

void cVirtualMemory::mapShared(uint64 offset, uint64 length)
{
    checkRange(offset, length);

    // MAP_FIXED replaces the pages of the reservation in place. The new
    // anonymous MAP_SHARED pages survive fork(), so parent and child share them.
    void* mem = mmap(m_base + offset,
                     (size_t)length,
                     PROT_READ | PROT_WRITE,
                     MAP_FIXED | MAP_SHARED | MAP_ANONYMOUS,
                     -1,
                     0);
    if (mem == MAP_FAILED)
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
}

void cVirtualMemory::resetPrivate(uint64 offset, uint64 length)
{
    checkRange(offset, length);

    // A fresh private mapping is zero-filled and drops any shared pages
    void* mem = mmap(m_base + offset,
                     (size_t)length,
                     PROT_READ | PROT_WRITE,
                     MAP_FIXED | MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE,
                     -1,
                     0);
    if (mem == MAP_FAILED)
    {
        cString msg = cOS::getLastErrorString();
        XSTL_THROW(cException, msg.getBuffer());
    }
}

uint64 cVirtualMemory::getPageSize()
{
    return (uint64)sysconf(_SC_PAGESIZE);
}
