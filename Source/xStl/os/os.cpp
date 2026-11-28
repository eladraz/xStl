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
/*
 * os.cpp
 *
 * Implementation file.
 * All the code for the OS in this file is for all platforms.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/sarray.h"
#include "xStl/enc/random.h"
#include "xStl/os/mutex.h"
#include "xStl/os/lock.h"
#include "xStl/os/os.h"
#include "xStl/except/exception.h"

/* TODO! Left for cOS global implementation */

// The virtual millisecond clock (test hook)
static bool g_virtualTimeOn = false;
static uint64 g_virtualTimeMs = 0;

uint64 cOS::getTickMilliseconds()
{
    if (g_virtualTimeOn)
        return g_virtualTimeMs;
    return getMonotonicNanoseconds() / 1000000ULL;
}

uint32 cOS::getTickCount()
{
    return (uint32)(getTickMilliseconds() & 0xFFFFFFFFULL);
}

void cOS::setVirtualTimeMilliseconds(uint64 milliseconds)
{
    g_virtualTimeMs = milliseconds;
    g_virtualTimeOn = true;
}

void cOS::advanceVirtualTimeMilliseconds(uint64 milliseconds)
{
    if (!g_virtualTimeOn)
        XSTL_THROW(cException, EXCEPTION_VIOLATION);
    g_virtualTimeMs += milliseconds;
}

void cOS::clearVirtualTime()
{
    g_virtualTimeOn = false;
}

bool cOS::isVirtualTime()
{
    return g_virtualTimeOn;
}
