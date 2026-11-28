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

#ifndef __TBA_XSTL_TREESET_H
#define __TBA_XSTL_TREESET_H

/**
 * @addtogroup xstl_data_containers
 * @{
 */

/**
 * @file treeSet.h
 * @brief cTreeSet, an ordered set (red-black tree).
 *
 * @author Elad Raz
 */

#include "xStl/data/treeMap.h"

/// The empty value of the entries of a cTreeSet
struct cTreeSetNoValue
{
};

/**
 * @brief Ordered set. Iterates in the order of 'Less', as the C++ standard set.
 *
 * @tparam K The type of the elements.
 * @tparam Less The comparator (a functor, as cLess).
 */
template <class K, class Less = cLess<K> >
class cTreeSet
{
private:
    typedef cTreeMap<K, cTreeSetNoValue, Less> MapType;

public:
    /// Iterator (getKey() is the element)
    typedef typename MapType::iterator iterator;
    /// Same as iterator: the elements can not be changed
    typedef typename MapType::const_iterator const_iterator;

    /**
     * @brief Add an element.
     *
     * @return True if it was added, false if it was already in the set.
     */
    bool add(const K& key)
    {
        if (m_map.hasKey(key))
            return false;
        m_map.append(key, cTreeSetNoValue());
        return true;
    }

    /// @return True if the element is in the set.
    bool isIn(const K& key) const
    {
        return m_map.hasKey(key);
    }

    /// Remove an element. @throws cException if it is not in the set.
    void remove(const K& key)
    {
        m_map.remove(key);
    }

    /// Remove the element at the iterator; the iterator moves to the next.
    void remove(iterator& position)
    {
        m_map.remove(position);
    }

    /// Remove every element.
    void removeAll()
    {
        m_map.removeAll();
    }

    /// @return The number of elements.
    uint getSize() const
    {
        return m_map.getSize();
    }

    /// @return True if the set is empty.
    bool isEmpty() const
    {
        return m_map.isEmpty();
    }

    /// @return The smallest element. @throws cException if empty.
    const K& getFirst() const
    {
        CHECK(!m_map.isEmpty());
        return m_map.begin().getKey();
    }

    /// @return The largest element. @throws cException if empty.
    const K& getLast() const
    {
        CHECK(!m_map.isEmpty());
        const_iterator i = m_map.end();
        i.prev();
        return i.getKey();
    }

    /// @return The elements in ascending order.
    cList<K> keys() const
    {
        return m_map.keys();
    }

    /// Exchange the content with another set.
    void swap(cTreeSet& other)
    {
        m_map.swap(other.m_map);
    }

    /// @return The first element.
    iterator begin() { return m_map.begin(); }
    /// @return The first element.
    const_iterator begin() const { return m_map.begin(); }
    /// @return The position after the last element.
    iterator end() { return m_map.end(); }
    /// @return The position after the last element.
    const_iterator end() const { return m_map.end(); }
    /// @return The element, or end().
    iterator find(const K& key) { return m_map.find(key); }
    /// @return The element, or end().
    const_iterator find(const K& key) const { return m_map.find(key); }
    /// @return The first element not less than 'key', or end().
    iterator lowerBound(const K& key) { return m_map.lowerBound(key); }
    /// @return The first element not less than 'key', or end().
    const_iterator lowerBound(const K& key) const
    {
        return m_map.lowerBound(key);
    }
    /// @return The first element greater than 'key', or end().
    iterator upperBound(const K& key) { return m_map.upperBound(key); }
    /// @return The first element greater than 'key', or end().
    const_iterator upperBound(const K& key) const
    {
        return m_map.upperBound(key);
    }

private:
    MapType m_map;
};

/** @} */
#endif // __TBA_XSTL_TREESET_H
