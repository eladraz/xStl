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

#ifndef __TBA_STL_STABLESORT_H
#define __TBA_STL_STABLESORT_H

/**
 * @addtogroup xstl_utils
 * @{
 */

/**
 * @file stableSort.h
 * @brief t_stableSort: a stable merge sort over a cArray buffer.
 *
 * @author Elad Raz
 */

#include "xStl/types.h"
#include "xStl/utils/move.h"
#include "xStl/utils/algorithm.h"
#include "xStl/data/array.h"
#include "xStl/except/exception.h"

/**
 * @brief The merge sort for t_stableSort, using a temporary cArray buffer.
 */
template <class ITR, class T, class LESS>
struct cStableSortImpl
{
    enum { RUN = 8 };

    /// Destroys the constructed temporary elements, also on an exception
    struct cBufferGuard
    {
        explicit cBufferGuard(T* buffer) : m_buffer(buffer), m_constructed(0) {}
        ~cBufferGuard()
        {
            for (ptrdiff_t i = 0; i < m_constructed; i++)
                m_buffer[i].~T();
        }
        T* m_buffer;
        ptrdiff_t m_constructed;
    private:
        cBufferGuard(const cBufferGuard&);
        cBufferGuard& operator = (const cBufferGuard&);
    };

    /// Stable insertion sort
    static void insertionSort(ITR first, ITR last, LESS less)
    {
        for (ITR i = first; i != last; ++i)
        {
            if (i == first)
                continue;
            T value(XSTL_MOVE_OR_COPY(*i));
            ITR j = i;
            while ((j != first) && less(value, *(j - 1)))
            {
                *j = XSTL_MOVE_OR_COPY(*(j - 1));
                --j;
            }
            *j = XSTL_MOVE_OR_COPY(value);
        }
    }

    /// Merge the sorted [a, am) and [am, ae) into out; ties take the left one
    template <class SRC, class DST>
    static void merge(SRC a, SRC am, SRC ae, DST out, LESS less)
    {
        SRC b = am;
        while ((a != am) && (b != ae))
        {
            if (less(*b, *a))
            {
                *out = XSTL_MOVE_OR_COPY(*b);
                ++b;
            } else
            {
                *out = XSTL_MOVE_OR_COPY(*a);
                ++a;
            }
            ++out;
        }
        while (a != am)
        {
            *out = XSTL_MOVE_OR_COPY(*a);
            ++a;
            ++out;
        }
        while (b != ae)
        {
            *out = XSTL_MOVE_OR_COPY(*b);
            ++b;
            ++out;
        }
    }

    static void sort(ITR first, ITR last, LESS less)
    {
        const ptrdiff_t n = last - first;
        if (n < 2)
            return;
        for (ITR i = first; i < last; )
        {
            ITR e = ((last - i) > RUN) ? (i + RUN) : last;
            insertionSort(i, e, less);
            i = e;
        }
        if (n <= RUN)
            return;

        // Raw storage in a cArray, so that move-only elements (which cArray<T>
        // itself cannot hold) work. The elements are default constructed.
        // The byte buffer comes from new uint8[], which is aligned for any
        // fundamental type; over-aligned element types are not supported.
        const uint64 bytes = static_cast<uint64>(n) * sizeof(T);
        ASSERT(bytes / sizeof(T) == static_cast<uint64>(n));
        if ((bytes / sizeof(T) != static_cast<uint64>(n)) ||
            (bytes > static_cast<uint64>(~static_cast<uint>(0))))
        {
            XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
        }
        cArray<uint8> storage(static_cast<uint>(bytes));
        cBufferGuard guard(reinterpret_cast<T*>(storage.getBuffer()));
        T* buf = guard.m_buffer;
        for (ptrdiff_t i = 0; i < n; i++)
        {
            new (buf + i, cPlacementTag()) T();
            guard.m_constructed++;
        }
        bool inBuffer = false;
        for (ptrdiff_t width = RUN; width < n; width *= 2)
        {
            for (ptrdiff_t at = 0; at < n; at += 2 * width)
            {
                const ptrdiff_t mid = ((n - at) > width) ? (at + width) : n;
                const ptrdiff_t end = ((n - at) > 2 * width) ? (at + 2 * width) : n;
                if (inBuffer)
                    merge(buf + at, buf + mid, buf + end, first + at, less);
                else
                    merge(first + at, first + mid, first + end, buf + at, less);
            }
            inBuffer = !inBuffer;
        }
        if (inBuffer)
        {
            for (ptrdiff_t i = 0; i < n; i++)
                *(first + i) = XSTL_MOVE_OR_COPY(buf[i]);
        }
    }
};

/// Deduce the element type T from a pointer to an element
template <class ITR, class LESS, class T>
inline void cStableSortDispatch(ITR first, ITR last, LESS less, T*)
{
    cStableSortImpl<ITR, T, LESS>::sort(first, last, less);
}

/**
 * @brief Sort a range, keeping the order of equal elements (merge sort).
 *
 * @details Uses a temporary cArray (raw storage) of the size of the range, so
 *    the element type must be default constructible.
 *
 * @param first The beginning of the range.
 * @param last The end of the range.
 * @param less Strict weak ordering functor.
 */
template <class ITR, class LESS>
void t_stableSort(ITR first, ITR last, LESS less)
{
    if (last - first < 2)
        return;
    cStableSortDispatch(first, last, less, cAddressOf(*first));
}

/// t_stableSort with operator `<`
template <class ITR>
void t_stableSort(ITR first, ITR last)
{
    t_stableSort(first, last, cDefaultLess());
}

/** @} */
#endif // __TBA_STL_STABLESORT_H
