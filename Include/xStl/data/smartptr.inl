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
 * smartptr.inl
 *
 * Implementation code of cSmartPtr object.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/os/lock.h"
#include "xStl/except/exception.h"
#ifdef XSTL_HAS_CXX11
    #include "xStl/utils/move.h"
#endif

/*
 * An empty smart-pointer (m_object == NULL) owns no counter: m_referenceCounter
 * is NULL exactly when m_object is NULL. A counter is created only when a
 * non-NULL pointer is adopted.
 *
 * When XSTL_COUNTER_ATOMIC is defined (C++11, GCC/Clang) the counter is
 * lock-free and the global smart-pointer lock is not taken.
 */

template<class T>
cSmartPtr<T>::cSmartPtr() :
    m_object(NULL),
    m_referenceCounter(NULL),
    m_destructionType(SMARTPTR_DESTRUCT_DELETE)
{
}

template<class T>
cSmartPtr<T>::cSmartPtr(T* object, DestructionMethod destructionType /* = SMARTPTR_DESTRUCT_DELETE */) :
    m_object(object),
    m_referenceCounter(NULL),
    m_destructionType(destructionType)
{
    if (m_object != NULL)
    {
        try
        {
            m_referenceCounter = new cCounter(1);
        }
        catch (...)
        {
            // The adopted object is owned by this smart-pointer: do not leak it
            destroyObject(m_object, m_destructionType);
            m_object = NULL;
            throw;
        }
        ASSERT(m_referenceCounter != NULL);
    }
}

template<class T>
void cSmartPtr<T>::destroyObject(T* object, DestructionMethod destructionType)
{
    switch (destructionType)
    {
    case SMARTPTR_DESTRUCT_NONE: break;
    case SMARTPTR_DESTRUCT_DELETE:       delete object; break;
    case SMARTPTR_DESTRUCT_ARRAY_DELETE: delete[] object; break;
    default:
        // ERROR.
        ASSERT(false);
    }
}

template<class T>
void cSmartPtr<T>::rawMove(cSmartPtr<T>& source)
{
    // No reference is released here: this must hold none
    m_object = source.m_object;
    m_referenceCounter = source.m_referenceCounter;
    m_destructionType = source.m_destructionType;
    source.m_object = NULL;
    source.m_referenceCounter = NULL;
    source.m_destructionType = SMARTPTR_DESTRUCT_DELETE;
}

template<class T>
void cSmartPtr<T>::free()
{
    // An empty pointer owns nothing
    if (m_referenceCounter == NULL)
    {
        ASSERT(m_object == NULL);
        m_object = NULL;
        return;
    }

    // Decrease the reference
    if (decreaseAndTest())
    {
        if (m_object != NULL)
        {
            // Destroy the object
            destroyObject(m_object, m_destructionType);
        }

        delete m_referenceCounter;
    }
    m_referenceCounter = NULL;
    m_object = NULL;
}

template<class T>
bool cSmartPtr<T>::decreaseAndTest()
{
#ifdef XSTL_COUNTER_ATOMIC
    // Lock-free (acq_rel) decrease
    return (m_referenceCounter->decrease() == 0);
#else
    // Protect the atomic operation of decreasing and testing
    cLock lock(cSmartPtrLockable::getInstance().globalSmartPtrLock);
    return (m_referenceCounter->decrease() == 0);
#endif
}

template<class T>
cSmartPtr<T>::~cSmartPtr()
{
    free();
}

template<class T>
cSmartPtr<T>::cSmartPtr(const cSmartPtr<T>& other) :
    m_object(NULL),
    m_referenceCounter(NULL),
    m_destructionType(SMARTPTR_DESTRUCT_DELETE)
{
    attach(other);
}

#ifdef XSTL_HAS_CXX11
template<class T>
cSmartPtr<T>::cSmartPtr(cSmartPtr<T>&& other) noexcept :
    m_object(NULL),
    m_referenceCounter(NULL),
    m_destructionType(SMARTPTR_DESTRUCT_DELETE)
{
    rawMove(other);
}

template<class T>
cSmartPtr<T>& cSmartPtr<T>::operator=(cSmartPtr<T>&& other) noexcept
{
    if (this != &other)
    {
        // other can live inside the object this pointer owns (a linked list):
        // take everything from both first and release the old reference last.
        cSmartPtr<T> old;
        old.rawMove(*this);
        rawMove(other);
    }
    return *this;
}
#endif // XSTL_HAS_CXX11

template<class T>
void cSmartPtr<T>::attach(const cSmartPtr<T>& other)
{
#ifndef XSTL_COUNTER_ATOMIC
    cLock lock(cSmartPtrLockable::getInstance().globalSmartPtrLock);
#endif
    m_referenceCounter = other.m_referenceCounter;
    m_destructionType = other.m_destructionType;
    m_object = other.m_object;
    if (m_referenceCounter != NULL)
    {
        m_referenceCounter->increase();
    }
}

template<class T>
cSmartPtr<T>& cSmartPtr<T>::operator=(T* other)
{
    // Re-adopting the object this pointer already owns must not free it.
    if (other == m_object)
    {
        return *this;
    }
    // Allocate first: if new throws, this smart-pointer is unchanged and the
    // counter is still NULL exactly when the object is NULL.
    cCounter* counter = NULL;
    if (other != NULL)
    {
        counter = new cCounter(1);
    }
    DestructionMethod method = m_destructionType;
    {
        cSmartPtr<T> old;
        old.rawMove(*this);
        m_object = other;
        m_referenceCounter = counter;
        m_destructionType = method;
    }
    return *this;
}

template<class T>
cSmartPtr<T>& cSmartPtr<T>::operator=(const cSmartPtr<T>& other)
{
    if (this != &other)
    {
        // Take the new reference first: other can live inside the object this
        // pointer owns (a linked list), which the release below can delete.
        cSmartPtr<T> fresh(other);
        cSmartPtr<T> old;
        old.rawMove(*this);
        rawMove(fresh);
    }
    return *this;
}

template<class T>
bool cSmartPtr<T>::operator == (const cSmartPtr<T>& other)
{
    if (m_object == other.m_object)
    {
        ASSERT(m_referenceCounter == other.m_referenceCounter);
        return true;
    }
    return false;
}

template<class T>
bool cSmartPtr<T>::operator != (const cSmartPtr<T>& other)
{
    return !(*this == other);
}

template<class T>
DestructionMethod cSmartPtr<T>::getDestructMethod()
{
    return m_destructionType;
}

template<class T>
void cSmartPtr<T>::setDestructMethod(DestructionMethod destructionType)
{
    m_destructionType = destructionType;
}

template<class T>
bool cSmartPtr<T>::isEmpty() const
{
    return (m_object == NULL);
}

/*
template<class T>
inline T* cSmartPtr<T>::getPointer()
{
    return m_object;
}

template<class T>
inline const T* cSmartPtr<T>::getPointer() const
{
    return m_object;
}
*/

template<class T>
const cCounter& cSmartPtr<T>::getCounter() const
{
    // An empty pointer owns no counter
    if (m_referenceCounter == NULL)
    {
        XSTL_THROW(cException, EXCEPTION_VIOLATION);
    }
    return *m_referenceCounter;
}
