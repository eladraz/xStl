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
 * counter.cpp
 *
 * Implementation file.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

#include "xStl/types.h"
#include "xStl/os/lock.h"
#include "xStl/data/counter.h"

cCounter::cCounter(counter_t initValue) :
    m_value(initValue)
    #if (!(defined(XSTL_NTDDK) || defined(XSTL_WINDOWS) || defined(XSTL_CE) || \
           defined(XSTL_COUNTER_ATOMIC)))
        ,m_lock()
    #endif
{
}

counter_t cCounter::getValue() const
{
    #ifdef XSTL_COUNTER_ATOMIC
        return __atomic_load_n(&m_value, __ATOMIC_ACQUIRE);
    #else
        return m_value;
    #endif
}

counter_t cCounter::increase()
{
    #ifdef XSTL_COUNTER_ATOMIC
        // A new reference needs no ordering: the caller already owns one
        return __atomic_add_fetch(&m_value, 1, __ATOMIC_RELAXED);
    #elif (!(defined(XSTL_NTDDK) || defined(XSTL_WINDOWS) || defined(XSTL_CE)))
        cLock lock(m_lock);
        m_value++;
        return m_value;
    #else
        return InterlockedIncrement((PLONG)&m_value);
    #endif
}

counter_t cCounter::decrease()
{
    #ifdef XSTL_COUNTER_ATOMIC
        // acq_rel: the thread which reaches zero sees every write the other
        // owners made before they released their references
        return __atomic_sub_fetch(&m_value, 1, __ATOMIC_ACQ_REL);
    #elif (!(defined(XSTL_NTDDK) || defined(XSTL_WINDOWS) || defined(XSTL_CE)))
        cLock lock(m_lock);
        m_value--;
        return m_value;
    #else
        return InterlockedDecrement((PLONG)&m_value);
    #endif
}

void cCounter::setValue(const counter_t& newValue)
{
    #ifdef XSTL_COUNTER_ATOMIC
        __atomic_store_n(&m_value, newValue, __ATOMIC_RELEASE);
    #elif (!(defined(XSTL_NTDDK) || defined(XSTL_WINDOWS) || defined(XSTL_CE)))
        cLock lock(m_lock);
        m_value = newValue;
    #else
        InterlockedExchange((PLONG)&m_value, newValue);
    #endif
}

cCounter& cCounter::operator++()
{
    increase();
    return *this;
}

cCounter& cCounter::operator--()
{
    decrease();
    return *this;
}

