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

#ifndef __TBA_STL_ALGORITHM_H
#define __TBA_STL_ALGORITHM_H

/**
 * @addtogroup xstl_utils
 * @{
 */

/**
 * @file algorithm.h
 * @brief Provide a set of template algorithms.
 *
 * @author Elad Raz
 */

#include "xStl/types.h"
#include "xStl/except/assert.h"
#include "xStl/utils/move.h"
#include "xStl/data/dualElement.h"


/**
 * @brief Return the lower of two values.
 *
 * Since the Visual C++ compiler uses the function names "min" and "max" as
 * reserved words, the names t_min and t_max are used. T must have operator `<`.
 * A copy constructor is not required.
 *
 * @tparam T The type of the values.
 * @param a The first value.
 * @param b The second value.
 * @return The lower of the two values.
 */
template <class T>
const T& t_min(const T& a, const T& b)
{
    return (a < b) ? a : b;
}
/**
 * @brief Return the greater of two values.
 *
 * See t_min. T must have operator `<`.
 *
 * @tparam T The type of the values.
 * @param a The first value.
 * @param b The second value.
 * @return The greater of the two values.
 */
template <class T>
const T& t_max(const T& a, const T& b)
{
    return (a < b) ? b : a;
}


/**
 * @brief Swap between two variables.
 *
 * T must have a copy constructor and an assignment operator (=).
 *
 * @tparam T The type of the variables.
 * @param a The first variable.
 * @param b The second variable.
 */
template <class T>
void t_swap(T& a, T& b)
{
    T c(a);
    a = b;
    b = c;
}

/**
 * @brief Convert a number to its positive value.
 *
 * T must have operator `<`, unary operator `-` and a copy constructor.
 *
 * @tparam T The type of the number.
 * @param a The number.
 * @return The absolute value of @a a.
 */
template <class T>
T t_abs(const T& a)
{
    if (a < 0) return -a;
    return a;
}

/**
 * @brief Absolute value of the signed integer types.
 *
 * Same result as the template for every value except the minimum, where
 * -a overflows (undefined behaviour); the minimum maps to itself (wraps).
 */
inline int t_abs(const int& a)
{
    return (a < 0) ? (int)(0u - (unsigned int)a) : a;
}
inline long t_abs(const long& a)
{
    return (a < 0) ? (long)(0ul - (unsigned long)a) : a;
}
inline long long t_abs(const long long& a)
{
    return (a < 0) ? (long long)(0ull - (unsigned long long)a) : a;
}

/**
 * @brief Scan a range for an element and return an iterator to it.
 *
 * The scan range is from @a begin to @a end, not including @a end. The function
 * uses a forward iterator (which has operator ++) and compares the elements
 * with operator ==. If the element is not found then the @a end iterator is
 * returned.
 *
 * @tparam ITR_FW The type of the forward iterator.
 * @tparam DATA The type of the searched object.
 * @param begin The iterator to the beginning of the range.
 * @param end The iterator to the end of the range.
 * @param object The object to look for.
 * @return An iterator to the first element which equals @a object, or @a end if
 *    it was not found.
 */
template <class ITR_FW, class DATA>
ITR_FW find(ITR_FW begin, ITR_FW end, DATA object)
{
    ITR_FW index = begin;
    while (index != end)
    {
        if (*index == object)
        {
            return index;
        }
        ++index;
    }
    return end;
}

/**
 * @brief Fill a range with an object.
 *
 * The range is from @a begin to @a end, not including @a end. The function uses
 * a forward iterator (which has operator ++).
 *
 * @tparam ITR_FW The type of the forward iterator.
 * @tparam DATA The type of the object.
 * @param begin The iterator to the beginning of the range.
 * @param end The iterator to the end of the range.
 * @param object The object to fill the range with.
 */
template <class ITR_FW, class DATA>
void fill(ITR_FW begin, ITR_FW end, DATA object)
{
    ITR_FW index = begin;
    while (index != end)
    {
        *index = object;
        index++;
    }
}

/**
 * @brief Compare two data structures: the section b1..e1 to the section b2..e2.
 *
 * The number of elements and their order must be the same.
 *
 * @tparam ITR_FW The type of the forward iterator.
 * @param b1 The beginning of the first range.
 * @param e1 The end of the first range.
 * @param b2 The beginning of the second range.
 * @param e2 The end of the second range.
 * @return True if both data-lists are equal.
 * @warning The function is not implemented yet. It contains `ASSERT(false)` and
 *    always returns true.
 */
template <class ITR_FW>
bool compare(ITR_FW b1, ITR_FW e1, ITR_FW b2, ITR_FW e2)
{
    ASSERT(false);
    // TODO!
    return true;
}

/*
    LIST_NODE<T> *src_data;
    LIST_NODE<T> *dst_data;

    src_data = this->m_first;
    dst_data = other.m_first;

    while ((src_data != NULL) && (dst_data != NULL))
    {
        if (!(src_data->information == dst_data->information))
        {
            // Both fields are not equal, return false
            return false;
        }
        // Carry on to the next data link
        src_data = src_data->next;
        dst_data = dst_data->next;
    }

    // In case the lists are not in the same order
    if ((src_data == NULL) && (dst_data == NULL))
    {
        return true;
    }

    return false;
*/

/**
 * @brief Sort a range using a bubble-sort and a bidirectional iterator.
 *
 * Later implementations on other iterators will be welcome. The elements are
 * ordered by operator `>`.
 *
 * @tparam ITR_BD The type of the bidirectional iterator.
 * @param begin The iterator to the beginning of the range.
 * @param end The iterator to the end of the range.
 */
template <class ITR_BD>
void bubbleSort(ITR_BD begin, ITR_BD end)
{
    if (begin == end)
        return;
    ITR_BD last = end - 1;
    ITR_BD prev_j = end;

    if (begin == last)
        return;

    for (ITR_BD i = begin; i != last; i++)
        for (ITR_BD j = last; j != i; j--)
        {
            prev_j = j - 1;
            if (*prev_j > *j)
            {
                t_swap(*j, *prev_j);
            }
        }
}

/**
 * @brief Rotate a number to the left by a fixed amount.
 *
 * Taken from the crypto template library. The amount must be lower than the
 * number of bits of T.
 *
 * @tparam T The type of the number.
 * @param x The number to rotate.
 * @param y The number of bits to rotate by.
 * @return The rotated number.
 */
template <class T> inline T rotlFixed(T x, unsigned int y)
{
    ASSERT(y < sizeof(T)*8);
    return (x<<y) | (x>>(sizeof(T)*8-y));
}

/**
 * @brief Rotate a number to the right by a fixed amount. See rotlFixed.
 *
 * @tparam T The type of the number.
 * @param x The number to rotate.
 * @param y The number of bits to rotate by.
 * @return The rotated number.
 */
template <class T> inline T rotrFixed(T x, unsigned int y)
{
    ASSERT(y < sizeof(T)*8);
    return (x>>y) | (x<<(sizeof(T)*8-y));
}

/**
 * @brief Rotate a number to the left by a variable amount. See rotlFixed.
 *
 * @tparam T The type of the number.
 * @param x The number to rotate.
 * @param y The number of bits to rotate by.
 * @return The rotated number.
 */
template <class T> inline T rotlVariable(T x, unsigned int y)
{
    ASSERT(y < sizeof(T)*8);
    return (x<<y) | (x>>(sizeof(T)*8-y));
}

/**
 * @brief Rotate a number to the right by a variable amount. See rotlFixed.
 *
 * @tparam T The type of the number.
 * @param x The number to rotate.
 * @param y The number of bits to rotate by.
 * @return The rotated number.
 */
template <class T> inline T rotrVariable(T x, unsigned int y)
{
    ASSERT(y < sizeof(T)*8);
    return (x>>y) | (x<<(sizeof(T)*8-y));
}

/**
 * @brief Rotate a number to the left. The amount is taken modulo the number of
 *    bits of T.
 *
 * @tparam T The type of the number.
 * @param x The number to rotate.
 * @param y The number of bits to rotate by.
 * @return The rotated number.
 */
template <class T> inline T rotlMod(T x, unsigned int y)
{
    y %= sizeof(T)*8;
    return (x<<y) | (x>>(sizeof(T)*8-y));
}

/**
 * @brief Rotate a number to the right. The amount is taken modulo the number of
 *    bits of T.
 *
 * @tparam T The type of the number.
 * @param x The number to rotate.
 * @param y The number of bits to rotate by.
 * @return The rotated number.
 */
template <class T> inline T rotrMod(T x, unsigned int y)
{
    y %= sizeof(T)*8;
    return (x>>y) | (x<<(sizeof(T)*8-y));
}


/*
 * ---------------------------------------------------------------------------
 * Sorting and searching (X36)
 *
 * All the functions work on pointers and on random-access iterators (operators
 * +, -, ++, --, <, [] and unary *). Under C++11 (XSTL_HAS_CXX11) elements are
 * moved, otherwise they are copied. The comparators are 'less' functors:
 * less(a, b) is true when a must be ordered before b.
 * ---------------------------------------------------------------------------
 */

/// Address of an object even if its type overloads operator &
template <class T>
inline T* cAddressOf(T& object)
{
    return reinterpret_cast<T*>(
        &const_cast<char&>(reinterpret_cast<const volatile char&>(object)));
}

/// The default 'less' functor: operator `<`
struct cDefaultLess
{
    template <class A, class B>
    bool operator () (const A& a, const B& b) const
    {
        return a < b;
    }
};

/// The default equality functor: operator `==`
struct cDefaultEqual
{
    template <class A, class B>
    bool operator () (const A& a, const B& b) const
    {
        return a == b;
    }
};

/**
 * @brief The implementation of t_sort for a value type T.
 *
 * @details The algorithm is an introsort and it is deterministic: the order in
 *    which equal elements end up is the same as the one of libstdc++'s
 *    the standard sort (the tests prove it against the standard sort). Do not change the scheme
 *    (pivot choice, partition, thresholds) without re-running that proof.
 */
template <class ITR, class T, class LESS>
struct cSortImpl
{
    /// Ranges of at most this size are left to the final insertion sort
    enum { THRESHOLD = 16 };

    static void swapItems(ITR a, ITR b)
    {
        T tmp(XSTL_MOVE_OR_COPY(*a));
        *a = XSTL_MOVE_OR_COPY(*b);
        *b = XSTL_MOVE_OR_COPY(tmp);
    }

    /// floor(log2(n)) for n > 0
    static ptrdiff_t log2Floor(ptrdiff_t n)
    {
        ptrdiff_t k = 0;
        while (n > 1)
        {
            n >>= 1;
            k++;
        }
        return k;
    }

    // ---- insertion sort ----

    /// Insert *last into the sorted range before it. A smaller element must exist.
    static void linearInsertUnguarded(ITR last, LESS less)
    {
        T value(XSTL_MOVE_OR_COPY(*last));
        ITR next = last;
        --next;
        while (less(value, *next))
        {
            *last = XSTL_MOVE_OR_COPY(*next);
            last = next;
            --next;
        }
        *last = XSTL_MOVE_OR_COPY(value);
    }

    static void insertionSort(ITR first, ITR last, LESS less)
    {
        if (first == last)
            return;
        for (ITR i = first + 1; i != last; ++i)
        {
            if (less(*i, *first))
            {
                // A new minimum: shift everything up by one
                T value(XSTL_MOVE_OR_COPY(*i));
                for (ITR j = i; j != first; --j)
                    *j = XSTL_MOVE_OR_COPY(*(j - 1));
                *first = XSTL_MOVE_OR_COPY(value);
            } else
            {
                linearInsertUnguarded(i, less);
            }
        }
    }

    static void finalInsertionSort(ITR first, ITR last, LESS less)
    {
        if (last - first > THRESHOLD)
        {
            insertionSort(first, first + THRESHOLD, less);
            for (ITR i = first + THRESHOLD; i != last; ++i)
                linearInsertUnguarded(i, less);
        } else
        {
            insertionSort(first, last, less);
        }
    }

    // ---- heap sort (the depth-limit fallback) ----

    static void pushHeap(ITR first, ptrdiff_t hole, ptrdiff_t top, T& value,
                         LESS less)
    {
        ptrdiff_t parent = (hole - 1) / 2;
        while ((hole > top) && less(*(first + parent), value))
        {
            *(first + hole) = XSTL_MOVE_OR_COPY(*(first + parent));
            hole = parent;
            parent = (hole - 1) / 2;
        }
        *(first + hole) = XSTL_MOVE_OR_COPY(value);
    }

    static void adjustHeap(ITR first, ptrdiff_t hole, ptrdiff_t length,
                           T& value, LESS less)
    {
        const ptrdiff_t top = hole;
        ptrdiff_t child = hole;
        while (child < (length - 1) / 2)
        {
            child = 2 * (child + 1);
            if (less(*(first + child), *(first + (child - 1))))
                child--;
            *(first + hole) = XSTL_MOVE_OR_COPY(*(first + child));
            hole = child;
        }
        if (((length & 1) == 0) && (child == (length - 2) / 2))
        {
            child = 2 * (child + 1);
            *(first + hole) = XSTL_MOVE_OR_COPY(*(first + (child - 1)));
            hole = child - 1;
        }
        pushHeap(first, hole, top, value, less);
    }

    static void makeHeap(ITR first, ITR last, LESS less)
    {
        const ptrdiff_t length = last - first;
        if (length < 2)
            return;
        ptrdiff_t parent = (length - 2) / 2;
        for (;;)
        {
            T value(XSTL_MOVE_OR_COPY(*(first + parent)));
            adjustHeap(first, parent, length, value, less);
            if (parent == 0)
                return;
            parent--;
        }
    }

    static void sortHeap(ITR first, ITR last, LESS less)
    {
        while (last - first > 1)
        {
            --last;
            T value(XSTL_MOVE_OR_COPY(*last));
            *last = XSTL_MOVE_OR_COPY(*first);
            adjustHeap(first, 0, last - first, value, less);
        }
    }

    static void heapSort(ITR first, ITR last, LESS less)
    {
        makeHeap(first, last, less);
        sortHeap(first, last, less);
    }

    // ---- quick sort ----

    /// Move the median of (a, b, c) into *result
    static void medianToFirst(ITR result, ITR a, ITR b, ITR c, LESS less)
    {
        if (less(*a, *b))
        {
            if (less(*b, *c))
                swapItems(result, b);
            else if (less(*a, *c))
                swapItems(result, c);
            else
                swapItems(result, a);
        } else if (less(*a, *c))
            swapItems(result, a);
        else if (less(*b, *c))
            swapItems(result, c);
        else
            swapItems(result, b);
    }

    /// Hoare partition of [first, last) around *pivot; the pivot is outside
    static ITR partition(ITR first, ITR last, ITR pivot, LESS less)
    {
        for (;;)
        {
            while (less(*first, *pivot))
                ++first;
            --last;
            while (less(*pivot, *last))
                --last;
            if (!(first < last))
                return first;
            swapItems(first, last);
            ++first;
        }
    }

    static void introLoop(ITR first, ITR last, ptrdiff_t depth, LESS less)
    {
        while (last - first > THRESHOLD)
        {
            if (depth == 0)
            {
                heapSort(first, last, less);
                return;
            }
            --depth;
            ITR mid = first + (last - first) / 2;
            medianToFirst(first, first + 1, mid, last - 1, less);
            ITR cut = partition(first + 1, last, first, less);
            introLoop(cut, last, depth, less);
            last = cut;
        }
    }

    static void sort(ITR first, ITR last, LESS less)
    {
        if (first == last)
            return;
        introLoop(first, last, 2 * log2Floor(last - first), less);
        finalInsertionSort(first, last, less);
    }
};

/// Deduce the element type T from a pointer to an element
template <class ITR, class LESS, class T>
inline void cSortDispatch(ITR first, ITR last, LESS less, T*)
{
    cSortImpl<ITR, T, LESS>::sort(first, last, less);
}

/**
 * @brief Sort a range (introsort, not stable).
 *
 * @details The order of elements which compare equal is exactly the one
 *    the standard sort of libstdc++ produces, so replacing the standard sort by t_sort does not
 *    change any output.
 *
 * @param first The beginning of the range.
 * @param last The end of the range.
 * @param less Strict weak ordering functor.
 */
template <class ITR, class LESS>
void t_sort(ITR first, ITR last, LESS less)
{
    if (first == last)
        return;
    // The element type is deduced from the address of the first element
    cSortDispatch(first, last, less, cAddressOf(*first));
}

/// t_sort with operator `<`
template <class ITR>
void t_sort(ITR first, ITR last)
{
    t_sort(first, last, cDefaultLess());
}

/**
 * @brief Return the first position in the sorted range whose element is not
 *    less than @a value.
 */
template <class ITR, class VALUE, class LESS>
ITR t_lowerBound(ITR first, ITR last, const VALUE& value, LESS less)
{
    ptrdiff_t count = last - first;
    while (count > 0)
    {
        const ptrdiff_t half = count / 2;
        ITR mid = first + half;
        if (less(*mid, value))
        {
            first = mid + 1;
            count -= half + 1;
        } else
        {
            count = half;
        }
    }
    return first;
}

/// t_lowerBound with operator `<`
template <class ITR, class VALUE>
ITR t_lowerBound(ITR first, ITR last, const VALUE& value)
{
    return t_lowerBound(first, last, value, cDefaultLess());
}

/**
 * @brief Return the first position in the sorted range whose element is
 *    greater than @a value.
 */
template <class ITR, class VALUE, class LESS>
ITR t_upperBound(ITR first, ITR last, const VALUE& value, LESS less)
{
    ptrdiff_t count = last - first;
    while (count > 0)
    {
        const ptrdiff_t half = count / 2;
        ITR mid = first + half;
        if (!less(value, *mid))
        {
            first = mid + 1;
            count -= half + 1;
        } else
        {
            count = half;
        }
    }
    return first;
}

/// t_upperBound with operator `<`
template <class ITR, class VALUE>
ITR t_upperBound(ITR first, ITR last, const VALUE& value)
{
    return t_upperBound(first, last, value, cDefaultLess());
}

/**
 * @brief Return true if the sorted range contains an element equivalent to
 *    @a value.
 */
template <class ITR, class VALUE, class LESS>
bool t_binarySearch(ITR first, ITR last, const VALUE& value, LESS less)
{
    ITR pos = t_lowerBound(first, last, value, less);
    return (pos != last) && !less(value, *pos);
}

/// t_binarySearch with operator `<`
template <class ITR, class VALUE>
bool t_binarySearch(ITR first, ITR last, const VALUE& value)
{
    return t_binarySearch(first, last, value, cDefaultLess());
}

/**
 * @brief Return the range [t_lowerBound, t_upperBound) of the elements
 *    equivalent to @a value, as a cDualElement (m_a is the beginning and m_b
 *    the end).
 */
template <class ITR, class VALUE, class LESS>
cDualElement<ITR, ITR> t_equalRange(ITR first, ITR last, const VALUE& value,
                                    LESS less)
{
    ITR lo = t_lowerBound(first, last, value, less);
    ITR hi = t_upperBound(lo, last, value, less);
    return cDualElement<ITR, ITR>(lo, hi);
}

/// t_equalRange with operator `<`
template <class ITR, class VALUE>
cDualElement<ITR, ITR> t_equalRange(ITR first, ITR last, const VALUE& value)
{
    return t_equalRange(first, last, value, cDefaultLess());
}

/**
 * @brief Remove the consecutive duplicates of a range.
 *
 * @details The first element of every run of equal elements is kept, the
 *    order is preserved. The elements after the returned iterator are left in
 *    a valid but unspecified state.
 *
 * @return The new end of the range.
 */
template <class ITR, class EQUAL>
ITR t_unique(ITR first, ITR last, EQUAL equal)
{
    if (first == last)
        return last;
    ITR out = first;
    ++first;
    for (; first != last; ++first)
    {
        if (!equal(*out, *first))
        {
            ++out;
            if (out != first)
                *out = XSTL_MOVE_OR_COPY(*first);
        }
    }
    ++out;
    return out;
}

/// t_unique with operator `==`
template <class ITR>
ITR t_unique(ITR first, ITR last)
{
    return t_unique(first, last, cDefaultEqual());
}

/**
 * @brief Find the first occurrence of the sequence [first2, last2) inside
 *    [first1, last1).
 *
 * @return The beginning of the match, or @a last1 if not found. An empty
 *    pattern matches at @a first1.
 */
template <class ITR1, class ITR2, class EQUAL>
ITR1 t_search(ITR1 first1, ITR1 last1, ITR2 first2, ITR2 last2, EQUAL equal)
{
    if (first2 == last2)
        return first1;
    for (; first1 != last1; ++first1)
    {
        ITR1 a = first1;
        ITR2 b = first2;
        while (equal(*a, *b))
        {
            ++a;
            ++b;
            if (b == last2)
                return first1;
            if (a == last1)
                return last1;
        }
    }
    return last1;
}

/// t_search with operator `==`
template <class ITR1, class ITR2>
ITR1 t_search(ITR1 first1, ITR1 last1, ITR2 first2, ITR2 last2)
{
    return t_search(first1, last1, first2, last2, cDefaultEqual());
}

/**
 * @brief Return true if [first1, last1) equals the same number of elements
 *    starting at @a first2.
 */
template <class ITR1, class ITR2, class EQUAL>
bool t_equal(ITR1 first1, ITR1 last1, ITR2 first2, EQUAL equal)
{
    for (; first1 != last1; ++first1, ++first2)
    {
        if (!equal(*first1, *first2))
            return false;
    }
    return true;
}

/// t_equal with operator `==`
template <class ITR1, class ITR2>
bool t_equal(ITR1 first1, ITR1 last1, ITR2 first2)
{
    return t_equal(first1, last1, first2, cDefaultEqual());
}

/// Return true if the range is ordered (no element is less than its predecessor)
template <class ITR, class LESS>
bool t_isSorted(ITR first, ITR last, LESS less)
{
    if (first == last)
        return true;
    ITR prev = first;
    for (++first; first != last; ++first)
    {
        if (less(*first, *prev))
            return false;
        prev = first;
    }
    return true;
}

/// t_isSorted with operator `<`
template <class ITR>
bool t_isSorted(ITR first, ITR last)
{
    return t_isSorted(first, last, cDefaultLess());
}

/** @} */

#endif // __TBA_STL_ALGORITHM_H
