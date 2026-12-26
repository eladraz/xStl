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
 * hash.inl
 *
 * Implementation code of the cHash template class.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/except/trace.h"
#include "xStl/except/assert.h"
#include "xStl/data/hash.h"

template <class IndexType, class FieldType>
cHash<IndexType, FieldType>::cHash(uint vectorSize /* = DefaultHashSearch*/) :
    m_hash(NULL),
    m_vectorSize(vectorSize),
    m_count(0)
{
    // A zero-cell table cannot hash a key (index % 0) and cannot grow.
    if (m_vectorSize == 0)
    {
        m_vectorSize = DefaultHashSearch;
    }
    initHash(m_vectorSize);
}

template <class IndexType, class FieldType>
void cHash<IndexType, FieldType>::initHash(uint vectorSize)
{
    ASSERT(m_hash == NULL);

    // Create an array of empty lists
    m_hash = new cArray<ListType>(vectorSize);
    m_count = 0;
}

template <class IndexType, class FieldType>
cHash<IndexType, FieldType>::cHash(const cHash<IndexType, FieldType>& other) :
    m_hash(NULL),
    m_vectorSize(0),
    m_count(0)
{
    // Call operator
    *this = other;
}

template <class IndexType, class FieldType>
cHash<IndexType, FieldType>::~cHash()
{
    freeHash();
}

template <class IndexType, class FieldType>
void cHash<IndexType, FieldType>::freeHash()
{
    ASSERT(m_hash != NULL);
    delete m_hash;
    m_hash = NULL;
}

template <class IndexType, class FieldType>
typename cHash<IndexType, FieldType>::ElementType*
    cHash<IndexType, FieldType>::findElement(const IndexType& index) const
{
    // Compute the position of the element in the array and scan its list
    ListType& cell = (*m_hash)[cHashFunction(index, m_hash->getSize())];
    for (typename ListType::iterator i = cell.begin(); i != cell.end(); i++)
    {
        if ((*i).m_a == index)
        {
            return &(*i);
        }
    }
    return NULL;
}

template <class IndexType, class FieldType>
void cHash<IndexType, FieldType>::append(const IndexType& index,
                                         const FieldType& data)
{
    // Test that the object is unique
    CHECK(findElement(index) == NULL);

    // Add the element in the end of the list of its cell.
    (*m_hash)[cHashFunction(index, m_hash->getSize())].append(
        ElementType(index, data));
    m_count++;

    // Keep the load factor at most 1
    if (m_count > m_hash->getSize())
    {
        grow();
    }
}

template <class IndexType, class FieldType>
void cHash<IndexType, FieldType>::grow()
{
    uint oldSize = m_hash->getSize();
    uint newSize = oldSize * 2;
    if (newSize <= oldSize)
    {
        // Empty (or overflowing) vector, nothing sensible to do
        return;
    }

    cArray<ListType>* newHash = new cArray<ListType>(newSize);
    for (uint i = 0; i < oldSize; i++)
    {
        ListType& cell = (*m_hash)[i];
        // Relink the nodes, in order, no copy of keys or values
        while (!cell.isEmpty())
        {
            typename ListType::ListNode* node = cell.detachFirst();
            (*newHash)[cHashFunction(node->information->m_a, newSize)]
                .linkLast(node);
        }
    }

    delete m_hash;
    m_hash = newHash;
}

template <class IndexType, class FieldType>
bool cHash<IndexType, FieldType>::hasKey(const IndexType& index) const
{
    return findElement(index) != NULL;
}

template <class IndexType, class FieldType>
FieldType* cHash<IndexType, FieldType>::lookup(const IndexType& index)
{
    ElementType* element = findElement(index);
    return (element == NULL) ? NULL : &element->m_b;
}

template <class IndexType, class FieldType>
const FieldType* cHash<IndexType, FieldType>::lookup(
    const IndexType& index) const
{
    const ElementType* element = findElement(index);
    return (element == NULL) ? NULL : &element->m_b;
}

template <class IndexType, class FieldType>
uint cHash<IndexType, FieldType>::getSize() const
{
    return m_count;
}

template <class IndexType, class FieldType>
bool cHash<IndexType, FieldType>::isEmpty() const
{
    return m_count == 0;
}

template <class IndexType, class FieldType>
void cHash<IndexType, FieldType>::remove(const IndexType &index)
{
    // Compute the position of the element in the array and scan its list
    ListType& cell = (*m_hash)[cHashFunction(index, m_hash->getSize())];
    typename ListType::iterator i = cell.begin();
    for (; i != cell.end(); i++)
    {
        if ((*i).m_a == index)
        {
            // Remove i from the list
            cell.remove(i);
            m_count--;
            return;
        }
    }

    // The index couldn't be found in the list
    XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
}

template <class IndexType, class FieldType>
void cHash<IndexType, FieldType>::removeAll()
{
    freeHash();
    initHash(m_vectorSize);
}

template <class IndexType, class FieldType>
void cHash<IndexType, FieldType>::keys(cList<IndexType>& ret) const
{
    for (uint i = 0; i < m_hash->getSize(); i++)
    {
        for (typename cList<ElementType>::iterator j = (*m_hash)[i].begin();
             j != (*m_hash)[i].end(); j++)
        {
            ret.append((*j).m_a);
        }
    }
}

template <class IndexType, class FieldType>
cList<IndexType> cHash<IndexType, FieldType>::keys() const
{
    cList<IndexType> ret;
    keys(ret);
    return ret;
}

template <class IndexType, class FieldType>
const cHash<IndexType, FieldType> & cHash<IndexType, FieldType>::operator =
    (const cHash<IndexType, FieldType> &other)
{
    if (this != &other)
    {
        /* Copy the global array */
        if (this->m_hash != NULL)
        {
            freeHash();
        }
        this->m_hash = new cArray<ListType>(*other.m_hash);
        m_vectorSize = other.m_vectorSize;
        m_count = other.m_count;
    }

    return *this;
}

template <class IndexType, class FieldType>
bool cHash<IndexType, FieldType>::operator == (
    const cHash<IndexType, FieldType> &other) const
{
    if (this == &other)
        return true;
    if (m_count != other.m_count)
    {
        return false;
    }

    for (uint i = 0; i < m_hash->getSize(); i++)
    {
        for (typename ListType::iterator j = (*m_hash)[i].begin();
             j != (*m_hash)[i].end(); j++)
        {
            const FieldType* value = other.lookup((*j).m_a);
            if ((value == NULL) || !(*value == (*j).m_b))
            {
                return false;
            }
        }
    }
    return true;
}

template <class IndexType, class FieldType>
FieldType & cHash<IndexType, FieldType>::operator [] (const IndexType &index)
{
    const cHash<IndexType, FieldType>* constThis = this;

    // Use the same reference
    return const_cast<FieldType&>((*constThis)[index]);
}

template <class IndexType, class FieldType>
const FieldType & cHash<IndexType, FieldType>::operator [] (
    const IndexType &index) const
{
    const ElementType* element = findElement(index);
    if (element == NULL)
    {
        XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
    }
    return element->m_b;
}
