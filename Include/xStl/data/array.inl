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
 * array.inl
 *
 * Implementation code of the cArray class.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/except/exception.h"

/*
 * Copy-assign one element. Move-only element types (cUniquePtr) are
 * supported by cArray as long as the copying members are never called.
 *
 * XSTL_ARRAY_COPY is used by the virtual members (copyFrom, copyRange,
 * append(const T&), append(const cArray&)) and by what they call: insert(),
 * which builds a temporary cArray with the pointer constructor. They are instantiated together with the class,
 * so for a move-only T they compile and throw EXCEPTION_VIOLATION if reached
 * at run time.
 *
 * XSTL_ARRAY_COPY_CT is used by changeSize(n, fill), the one copying member
 * that no virtual member reaches. It is instantiated only when called, so for a move-only T the call is a compile-time error: the message
 * names cArrayElementIsNotCopyAssignable<T>, an incomplete type.
 */
#ifdef XSTL_HAS_CXX11
template <class T> struct cArrayElementIsNotCopyAssignable;

template <class T>
inline auto cArrayCopyAssign(T& dst, const T& src, int) -> decltype(dst = src, void())
{
    dst = src;
}
template <class T>
inline void cArrayCopyAssign(T&, const T&, long)
{
    XSTL_THROW(cException, EXCEPTION_VIOLATION);
}
template <class T>
inline auto cArrayCopyAssignCT(T& dst, const T& src, int) -> decltype(dst = src, void())
{
    dst = src;
}
template <class T>
inline void cArrayCopyAssignCT(T&, const T&, long)
{
    (void)sizeof(cArrayElementIsNotCopyAssignable<T>); // T is not copyable
}
#define XSTL_ARRAY_COPY(dst, src) cArrayCopyAssign((dst), (src), 0)
#define XSTL_ARRAY_COPY_CT(dst, src) cArrayCopyAssignCT((dst), (src), 0)
#else
#define XSTL_ARRAY_COPY(dst, src) ((dst) = (src))
#define XSTL_ARRAY_COPY_CT(dst, src) ((dst) = (src))
#endif

template <class T>
cArray<T>::cArray(uint numberOfElements /* = 0*/,
                  uint pageSize /* = 0*/)
{
    // Init the array
    initArray(pageSize);

    // Create array if needed
	if (numberOfElements > 0)
	{
		m_size          = numberOfElements;
		m_allocatedArray = pageRound(m_size);
		m_array         = new T[m_allocatedArray];
        if (m_array == NULL)
        {
            XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
        }
	}
}

template <class T>
cArray<T>::cArray(const T* staticArray,
                  uint length,
                  uint pageSize /* = 0 */)
{
    ASSERT(staticArray != NULL);

    // Init the array
    initArray(pageSize);

    // Create array if needed
	if (length > 0)
	{
		m_size          = length;
		m_allocatedArray = pageRound(m_size);
		m_array         = new T[m_allocatedArray];
        if (m_array == NULL)
        {
                XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
        }

		// Copy the static array into the created array
        // Notice that operator = is used...
		for (uint i = 0; i < length; i++)
		{
			XSTL_ARRAY_COPY(m_array[i], staticArray[i]);
		}
	}
}

template <class T>
cArray<T>::cArray(const cArray<T>& other)
{
    // Init the array
    initArray(other.m_pageSize);

	// Create a new empty array at a default size and set the data
	copyFrom(other);
}

#ifdef XSTL_HAS_CXX11
template <class T>
cArray<T>::cArray(cArray<T>&& other) noexcept
{
    initArray(other.m_pageSize);
    m_array          = other.m_array;
    m_size           = other.m_size;
    m_allocatedArray = other.m_allocatedArray;
    other.m_array          = NULL;
    other.m_size           = 0;
    other.m_allocatedArray = 0;
}

template <class T>
cArray<T>& cArray<T>::operator = (cArray<T>&& other) noexcept
{
    if (this != &other)
    {
        freeArray();
        m_array          = other.m_array;
        m_size           = other.m_size;
        m_allocatedArray = other.m_allocatedArray;
        other.m_array          = NULL;
        other.m_size           = 0;
        other.m_allocatedArray = 0;
    }
    return *this;
}
#endif

template <class T>
uint cArray<T>::pageRound(uint bytes) const
{
	if (m_pageSize <= 1)
		return bytes;
	const uint remainder = bytes % m_pageSize;
	if (!remainder)
		return bytes;
	const uint extra = m_pageSize - remainder;
	if (bytes > MAX_UINT - extra)
		XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
	return bytes + extra;
}

template <class T>
void cArray<T>::initArray(uint pageSize)
{
    m_size = 0;
	m_array = NULL;

	m_allocatedArray = 0;
	m_pageSize      = pageSize;

}

template <class T>
void cArray<T>::copyFrom(const cArray<T> &other)
{
	freeArray();

	// Create a new empty array at a default size and set the data
	changeSize(other.m_size);

	for (uint index = 0; index < other.m_size; index++)
	{
		XSTL_ARRAY_COPY(m_array[index], other.m_array[index]);
	}
}

template <class T>
cArray<T>& cArray<T>::operator = (const cArray<T>& other)
{
	if (this != &other)
	{
		// If and only if the classes are DIFFERENT then
		// perform the assignment.
		copyFrom(other);

		return *this;
	}

	return *this;
}


template <class T>
cArray<T> cArray<T>::operator + (const cArray<T>& other)
{
	// Create new object, append the data and return it.
	return (cArray<T>(*this) += other);
}
template <class T>
cArray<T> cArray<T>::operator + (const T & object)
{
	// Create new object, append the data and return it.
	return (cArray<T>(*this) += object);
}


template <class T>
cArray<T>& cArray<T>::operator +=(const cArray<T>& other)
{
	append(other);
	return *this;
}
template <class T>
cArray<T>& cArray<T>::operator +=(const T & object)
{
	append(object);
	return *this;
}

template <class T>
cArray<T>::~cArray()
{
	freeArray();
}


template <class T>
void cArray<T>::freeArray()
{
	if (m_array != NULL)
	{
		/* Need to deallocate the memory */
		delete [] m_array;
		m_array = NULL;
	}
	m_size = 0;
	m_allocatedArray = 0;
}

template <class T>
uint cArray<T>::getSize() const
{
	return m_size;
}

template <class T>
uint cArray<T>::getPageSize() const
{
    return m_pageSize;
}

template <class T>
void cArray<T>::setPageSize(uint newPageSize)
{
    m_pageSize = newPageSize;
}

template <class T>
void cArray<T>::swap(cArray<T>& other)
{
    t_swap(m_array, other.m_array);
    t_swap(m_size, other.m_size);
    t_swap(m_allocatedArray, other.m_allocatedArray);
}

template <class T>
T& cArray<T>::operator [] (const uint index)
{
    if (index >= m_size)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    return m_array[index];
}

template <class T>
const T& cArray<T>::operator [] (const uint index) const
{
    ASSERT(index < m_size);
    if (index >= m_size)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
	return m_array[index];
}


template <class T>
void cArray<T>::changeSize(uint newSize,
                           bool preserveMemory /*= true*/)
{
    // Optimization. When freeing a memory and preserving the memory, the array
    // will remain untouched, until a second allocation is made
    if ((newSize == 0) && preserveMemory)
    {
        m_size = newSize;
        return;
    }

	if (newSize == 0)
	{
		freeArray();
	} else
	{
		if (preserveMemory)
		{
			if (newSize > m_allocatedArray)
			{
				/*
				 * Growing past the allocation: grow geometrically (as append
				 * does), so a loop of changeSize(size + 1) is amortised O(1).
				 * The new tail holds fresh default-constructed elements.
				 */
				uint newAlloc = pageRound(newSize);
				newAlloc = t_max(newAlloc, 2 * m_allocatedArray);
				if (m_allocatedArray != 0)
				{
					// (the first allocation stays exact: changeSize(n) on an
					// empty array constructs exactly n elements, as before)
					newAlloc = t_max(newAlloc, (uint)4);
				}
				reallocateBuffer(newAlloc);
				m_size = newSize;
				return;
			}

			uint new_alloc = pageRound(newSize);
			if ((m_pageSize > 0) && (new_alloc < m_allocatedArray) &&
			    ((m_allocatedArray - new_alloc) >= m_pageSize))
			{
				/* Shrinking by at least a page: give the memory back */
				m_size = newSize;
				reallocateBuffer(new_alloc);
				return;
			}

			/*
			 * Within the allocation: no reallocation. Elements past the logical
			 * size are reset to T(), so a shrink releases what they held and a
			 * regrow shows the same fresh elements a new buffer used to give.
			 */
			uint from = t_min(newSize, m_size);
			uint to   = t_max(newSize, m_size);
			for (uint index = from; index < to; index++)
			{
				m_array[index] = T();
			}
			m_size = newSize;
		} else
		{
			// Validate before releasing storage. Leave an empty array if new fails.
			const uint capacity = pageRound(newSize);
			freeArray();
			m_array = new T[capacity];
			if (m_array == NULL)
				XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
			m_allocatedArray = capacity;
			m_size = newSize;
		}
	}
}

template <class T>
T* cArray<T>::getBuffer() const
{
	return m_array;
}

template <class T>
void cArray<T>::reallocateBuffer(uint newAlloc)
{
    T* buffer = new T[newAlloc];
    if (buffer == NULL)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
    }
    if (m_array != NULL)
    {
        for (uint index = 0; index < m_size; index++)
        {
            buffer[index] = XSTL_MOVE_OR_COPY(m_array[index]);
        }
        delete [] m_array;
    }
    m_array = buffer;
    m_allocatedArray = newAlloc;
}

template <class T>
void cArray<T>::growForAppend(uint newSize)
{
    if (newSize > m_allocatedArray)
    {
        uint newAlloc = pageRound(newSize);
        newAlloc = t_max(newAlloc, 2 * m_allocatedArray);
        newAlloc = t_max(newAlloc, (uint)4);
        reallocateBuffer(newAlloc);
    }
    m_size = newSize;
}

template <class T>
void cArray<T>::append(const T& object)
{
    // 'object' may live inside this array: copy it before reallocating
    if ((m_size == m_allocatedArray) &&
        (&object >= m_array) && (&object < m_array + m_size))
    {
        uint where = (uint)(&object - m_array);
        growForAppend(m_size + 1);
        XSTL_ARRAY_COPY(m_array[m_size - 1], m_array[where]);
        return;
    }
    growForAppend(m_size + 1);
    XSTL_ARRAY_COPY(m_array[m_size - 1], object);
}

#ifdef XSTL_HAS_CXX11
template <class T>
void cArray<T>::append(T&& object)
{
    if ((m_size == m_allocatedArray) &&
        (&object >= m_array) && (&object < m_array + m_size))
    {
        T copy(t_move(object));
        growForAppend(m_size + 1);
        m_array[m_size - 1] = t_move(copy);
        return;
    }
    growForAppend(m_size + 1);
    m_array[m_size - 1] = t_move(object);
}
#endif

template <class T>
void cArray<T>::append(const cArray<T>& array)
{
    uint add_size = array.m_size;
    if (add_size == 0)
    {
        return;
    }
    // Appending an array to itself: the source moves when reallocated
    insert(m_size, array.m_array, add_size);
}

template <class T>
bool cArray<T>::isEmpty() const
{
    return m_size == 0;
}

template <class T>
T& cArray<T>::getFirst()
{
    return (*this)[0];
}

template <class T>
const T& cArray<T>::getFirst() const
{
    return (*this)[0];
}

template <class T>
T& cArray<T>::getLast()
{
    if (m_size == 0)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    return m_array[m_size - 1];
}

template <class T>
const T& cArray<T>::getLast() const
{
    if (m_size == 0)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    return m_array[m_size - 1];
}

template <class T>
void cArray<T>::removeLast()
{
    if (m_size == 0)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    m_size--;
}

template <class T>
void cArray<T>::insert(uint index, const T& object)
{
    insert(index, &object, 1);
}

template <class T>
void cArray<T>::insert(uint index, const T* p, uint count)
{
    if (index > m_size)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    if (count == 0)
    {
        return;
    }

    uint oldSize = m_size;
    uint newSize = oldSize + count;
    if (newSize < oldSize)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }

    // The source points into this array: a reallocation or the shifting below
    // would overwrite it. Work on a private copy.
    if ((m_array != NULL) && (p >= m_array) && (p < m_array + m_size))
    {
        cArray<T> temp(p, count);
        insert(index, temp.m_array, count);
        return;
    }

    growForAppend(newSize);

    // Open the gap, back to front
    for (uint i = oldSize; i > index; i--)
    {
        m_array[i - 1 + count] = XSTL_MOVE_OR_COPY(m_array[i - 1]);
    }
    for (uint i = 0; i < count; i++)
    {
        XSTL_ARRAY_COPY(m_array[index + i], p[i]);
    }
}

template <class T>
void cArray<T>::remove(uint index, uint count /* = 1 */)
{
    if ((index > m_size) || (count > m_size - index))
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    for (uint i = index + count; i < m_size; i++)
    {
        m_array[i - count] = XSTL_MOVE_OR_COPY(m_array[i]);
    }
    m_size -= count;
}

template <class T>
void cArray<T>::reserve(uint capacity)
{
    if (capacity > m_allocatedArray)
    {
        reallocateBuffer(capacity);
    }
}

template <class T>
uint cArray<T>::getCapacity() const
{
    return m_allocatedArray;
}

template <class T>
void cArray<T>::changeSize(uint newSize, const T& fill)
{
    // 'fill' may live inside this array
    T value(fill);
    uint oldSize = m_size;
    changeSize(newSize);
    for (uint i = oldSize; i < newSize; i++)
    {
        XSTL_ARRAY_COPY_CT(m_array[i], value);
    }
}

template <class T>
void cArray<T>::copyRange(const cArray<T>& other,
                          uint startLocation,
                          uint count)
{
	if ((startLocation > other.m_size) ||
	    (count > (other.m_size - startLocation)))
	{
		XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
	}

	/* Reinit array */
	changeSize(count, false);

	/* Copy the data */
	for (uint i = 0; i < count; i++)
	{
		XSTL_ARRAY_COPY(m_array[i], other.m_array[i + startLocation]);
	}
}

/*
 * ostream & operator << (ostream &out, const cArray& object)
 *
 * Convert the array into printable array characters.
 * This function will be used in the cout function
 * As an example: cout << cArray<int>(5, 10, 1) << endl;
 *
 * Note the cascading will work only if the class T has
 * a basic_ostream wrapper.
 */
template <class S, class OSTREAM>
OSTREAM& operator << (OSTREAM &out, const cArray<S>& object)
{
	uint index;

	out << "[";

	if (object.m_size > 0)
	{
		for (index = 0; index < object.m_size - 1; index++)
		{
			out << object.m_array[index] << ", ";
		}

		out << object.m_array[object.m_size - 1];
	}

	out << "]";

	return out;
}
