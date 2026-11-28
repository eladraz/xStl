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

#ifndef __TBA_STL_UNIQUEPTR_H
#define __TBA_STL_UNIQUEPTR_H

/**
 * @addtogroup xstl_data_pointers
 * @{
 */

/**
 * @file uniquePtr.h
 * @brief cUniquePtr, a move-only owning pointer (C++11 only).
 */

#include "xStl/types.h"
#include "xStl/utils/move.h"

#ifdef XSTL_HAS_CXX11

/**
 * Sole owner of a heap object allocated with operator new. The object is
 * deleted when the owner is destroyed, reset or assigned over. Ownership is
 * transferred only by move. A cUniquePtr<Derived> converts to a
 * cUniquePtr<Base> by move; Base needs a virtual destructor in that case.
 * Scalar new only: the object is released with delete, there is no array form
 * (do not give it memory from new[]).
 *
 * Move construction and assignment do not throw, so a cUniquePtr can be
 * stored in a cArray (it is moved on growth) or in any other xStl container.
 */
template <class T>
class cUniquePtr
{
public:
    /// Empty pointer
    cUniquePtr() : m_ptr(NULL) {}

    /// Take ownership of 'ptr' (may be NULL)
    explicit cUniquePtr(T* ptr) : m_ptr(ptr) {}

    /// Move constructor, 'other' becomes empty
    cUniquePtr(cUniquePtr<T>&& other) noexcept : m_ptr(other.release()) {}

    /// Move from a pointer to a derived class (U* must convert to T*)
    template <class U>
    cUniquePtr(cUniquePtr<U>&& other) noexcept : m_ptr(other.release()) {}

    /// Copying is forbidden
    cUniquePtr(const cUniquePtr<T>&) = delete;
    cUniquePtr<T>& operator=(const cUniquePtr<T>&) = delete;

    /// Deletes the owned object
    ~cUniquePtr() { destroy(m_ptr); }

    /// Move assignment: the current object is deleted, 'other' becomes empty
    cUniquePtr<T>& operator=(cUniquePtr<T>&& other) noexcept
    {
        reset(other.release());
        return *this;
    }

    /// Move assignment from a pointer to a derived class
    template <class U>
    cUniquePtr<T>& operator=(cUniquePtr<U>&& other) noexcept
    {
        reset(other.release());
        return *this;
    }

    /// The owned pointer (ownership is kept), or NULL
    T* getPointer() const { return m_ptr; }

    /// Give up ownership without deleting. The pointer becomes empty.
    T* release() noexcept
    {
        T* ptr = m_ptr;
        m_ptr = NULL;
        return ptr;
    }

    /// Delete the owned object and own 'ptr' instead. reset(getPointer()) is
    /// a no-op, the object is not deleted.
    void reset(T* ptr = NULL)
    {
        T* old = m_ptr;
        m_ptr = ptr;
        if (old != ptr)
            destroy(old);
    }

    /// Exchange the owned pointers
    void swap(cUniquePtr<T>& other) noexcept
    {
        T* tmp = m_ptr;
        m_ptr = other.m_ptr;
        other.m_ptr = tmp;
    }

    /// @return true when nothing is owned
    bool isEmpty() const { return m_ptr == NULL; }

    T* operator->() const { return m_ptr; }
    T& operator*() const { return *m_ptr; }

    /// Pointer identity
    bool operator==(const cUniquePtr<T>& other) const { return m_ptr == other.m_ptr; }
    bool operator!=(const cUniquePtr<T>& other) const { return m_ptr != other.m_ptr; }

private:
    static void destroy(T* ptr) { delete ptr; }

    T* m_ptr;
};

#endif // XSTL_HAS_CXX11

/**
 * @}
 */

#endif // __TBA_STL_UNIQUEPTR_H
