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

#ifndef __TBA_XSTL_TREEMAP_H
#define __TBA_XSTL_TREEMAP_H

/**
 * @addtogroup xstl_data_containers
 * @{
 */

/**
 * @file treeMap.h
 * @brief cTreeMap, an ordered associative container (red-black tree).
 *
 * @details The iteration order is the order of the comparator, the same
 *    order the C++ standard map gives for the same comparator. Every entry lives in its
 *    own node: iterators and references stay valid until the entry is
 *    removed.
 *
 * @author Elad Raz
 */

#include "xStl/types.h"
#include "xStl/os/osdef.h"
#include "xStl/operators.h"
#include "xStl/exceptions.h"
#include "xStl/except/trace.h"
#include "xStl/except/exception.h"
#include "xStl/data/list.h"
#include "xStl/utils/move.h"

/**
 * @brief The default key comparator: a < b.
 *
 * @tparam T The type of the keys. It must have operator <.
 */
template <class T>
struct cLess
{
    /**
     * @brief Strict weak ordering test.
     *
     * @return True if a precedes b.
     */
    bool operator () (const T& a, const T& b) const
    {
        return a < b;
    }
};

/// Select T or const T (helper of the tree iterators)
template <bool IsConst, class T> struct cTreeConstSelect
{
    typedef T type;
};
template <class T> struct cTreeConstSelect<true, T>
{
    typedef const T type;
};

/**
 * @brief Ordered map implemented as a red-black tree.
 *
 * @details Lookup, append and remove cost O(log n). keys() and the iterators
 *    visit the entries in the order of 'Less'. Two keys a and b are equal when
 *    neither Less(a, b) nor Less(b, a) holds.
 *
 * @tparam K The type of the keys.
 * @tparam V The type of the values. It may be move-only when the compiler
 *    supports C++11.
 * @tparam Less The key comparator (a functor, as cLess). It is
 *    default-constructed for every operation: stateful comparators are not
 *    supported.
 *
 * @note Move construction, move assignment and swap() exchange the nodes:
 *    iterators to entries follow their entries, but an iterator at end() stays
 *    bound to the map it was taken from (it is not valid for the other map).
 */
template <class K, class V, class Less = cLess<K> >
class cTreeMap
{
private:
    struct Node
    {
        explicit Node(const K& key) :
            m_key(key), m_value(), m_left(NULL), m_right(NULL),
            m_parent(NULL), m_red(true)
        {
        }
        Node(const K& key, const V& value) :
            m_key(key), m_value(value), m_left(NULL), m_right(NULL),
            m_parent(NULL), m_red(true)
        {
        }
#ifdef XSTL_HAS_CXX11
        Node(const K& key, V&& value) :
            m_key(key), m_value(t_move(value)), m_left(NULL), m_right(NULL),
            m_parent(NULL), m_red(true)
        {
        }
#endif
        K m_key;
        V m_value;
        Node* m_left;
        Node* m_right;
        Node* m_parent;
        bool m_red;
    };

public:
    /**
     * @brief Bidirectional iterator in key order.
     *
     * @details end() is a valid position that can be decremented. An iterator
     *    stays valid until the entry it points to is removed.
     */
    template <bool IsConst>
    class Iter
    {
    public:
        /// The type of getValue()
        typedef typename cTreeConstSelect<IsConst, V>::type ValueType;

        /// Default constructor: an iterator which is not in any map.
        Iter() : m_node(NULL), m_tree(NULL)
        {
        }

        /// Copy, and the conversion from iterator to const_iterator
        Iter(const Iter<false>& other) :
            m_node(other.m_node), m_tree(other.m_tree)
        {
        }

        /// @return The key of the entry.
        const K& getKey() const
        {
            CHECK(m_node != NULL);
            return m_node->m_key;
        }

        /// @return The value of the entry.
        ValueType& getValue() const
        {
            CHECK(m_node != NULL);
            return m_node->m_value;
        }

        /// @return True if the iterator is at end().
        bool isEnd() const
        {
            return m_node == NULL;
        }

        /// Move to the following entry (stays at end() when there is none).
        void next()
        {
            if (m_node == NULL)
                return;
            if (m_node->m_right != NULL)
            {
                m_node = cTreeMap::leftmost(m_node->m_right);
                return;
            }
            Node* p = m_node->m_parent;
            while ((p != NULL) && (m_node == p->m_right))
            {
                m_node = p;
                p = p->m_parent;
            }
            m_node = p;
        }

        /// Move to the preceding entry. From end() it goes to the last entry.
        void prev()
        {
            CHECK(m_tree != NULL);
            if (m_node == NULL)
            {
                m_node = (m_tree->m_root == NULL) ?
                    NULL : cTreeMap::rightmost(m_tree->m_root);
                return;
            }
            if (m_node->m_left != NULL)
            {
                m_node = cTreeMap::rightmost(m_node->m_left);
                return;
            }
            Node* p = m_node->m_parent;
            while ((p != NULL) && (m_node == p->m_left))
            {
                m_node = p;
                p = p->m_parent;
            }
            // Decrementing begin() is undefined; it moves to end()
            m_node = p;
        }

        MAKE_INCREASE_OPERATORS(Iter)

        /// @return True if both point to the same position.
        bool operator == (const Iter& other) const
        {
            return m_node == other.m_node;
        }
        /// @return True if the positions differ.
        bool operator != (const Iter& other) const
        {
            return m_node != other.m_node;
        }

    private:
        friend class cTreeMap;
        template <bool C> friend class Iter;

        Iter(Node* node, const cTreeMap* tree) :
            m_node(node), m_tree(tree)
        {
        }

        Node* m_node;
        const cTreeMap* m_tree;
    };

    /// Iterator which may change the values
    typedef Iter<false> iterator;
    /// Iterator which can not change the values
    typedef Iter<true> const_iterator;

    /// The key comparator
    typedef Less LessType;

    /// Constructor: an empty map.
    cTreeMap() : m_root(NULL), m_count(0)
    {
    }

    /// Copy-constructor: duplicates every entry (same tree shape).
    cTreeMap(const cTreeMap& other) : m_root(NULL), m_count(0)
    {
        m_root = cloneTree(other.m_root, NULL);
        m_count = other.m_count;
    }

    /// Destructor
    ~cTreeMap()
    {
        removeAll();
    }

    /// Assignment (copy and swap).
    cTreeMap& operator = (const cTreeMap& other)
    {
        if (this != &other)
        {
            cTreeMap copy(other);
            swap(copy);
        }
        return *this;
    }

#ifdef XSTL_HAS_CXX11
    /// Move-constructor: takes the nodes of 'other', which becomes empty.
    cTreeMap(cTreeMap&& other) noexcept : m_root(other.m_root),
        m_count(other.m_count)
    {
        other.m_root = NULL;
        other.m_count = 0;
    }

    /// Move-assignment
    cTreeMap& operator = (cTreeMap&& other) noexcept
    {
        if (this != &other)
        {
            removeAll();
            swap(other);
        }
        return *this;
    }
#endif

    /**
     * @brief Exchange the content with another map. Iterators keep pointing
     *    to their entries, but an iterator at end() belongs to its old map.
     */
    void swap(cTreeMap& other)
    {
        Node* r = m_root;
        uint c = m_count;
        m_root = other.m_root;
        m_count = other.m_count;
        other.m_root = r;
        other.m_count = c;
    }

    /**
     * @brief Add a new entry.
     *
     * @param key The key. Must not exist.
     * @param value The value to copy.
     * @throws cException (assertion) if the key exists.
     */
    void append(const K& key, const V& value)
    {
        Node* parent;
        bool left;
        CHECK(findSlot(key, parent, left) == NULL);
        insertNode(new Node(key, value), parent, left);
    }

#ifdef XSTL_HAS_CXX11
    /// Add a new entry, moving the value.
    void append(const K& key, V&& value)
    {
        Node* parent;
        bool left;
        CHECK(findSlot(key, parent, left) == NULL);
        insertNode(new Node(key, t_move(value)), parent, left);
    }
#endif

    /**
     * @brief Find the value of a key, adding a default-constructed one when
     *    the key is missing (the subscript operator of the C++ standard map).
     *
     * @return The value.
     */
    V& getOrAppend(const K& key)
    {
        Node* parent;
        bool left;
        Node* n = findSlot(key, parent, left);
        if (n == NULL)
        {
            n = new Node(key);
            insertNode(n, parent, left);
        }
        return n->m_value;
    }

    /// @return The value of the key, or NULL if the key does not exist.
    V* lookup(const K& key)
    {
        Node* n = findNode(key);
        return (n == NULL) ? NULL : &n->m_value;
    }
    /// @return The value of the key, or NULL if the key does not exist.
    const V* lookup(const K& key) const
    {
        const Node* n = findNode(key);
        return (n == NULL) ? NULL : &n->m_value;
    }

    /// @return True if the key exists.
    bool hasKey(const K& key) const
    {
        return findNode(key) != NULL;
    }

    /// @throws cException (EXCEPTION_OUT_OF_RANGE) if the key is missing.
    V& operator [] (const K& key)
    {
        Node* n = findNode(key);
        if (n == NULL)
            XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
        return n->m_value;
    }
    /// @throws cException (EXCEPTION_OUT_OF_RANGE) if the key is missing.
    const V& operator [] (const K& key) const
    {
        const Node* n = findNode(key);
        if (n == NULL)
            XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
        return n->m_value;
    }

    /**
     * @brief Remove an entry.
     *
     * @throws cException (EXCEPTION_OUT_OF_RANGE) if the key is missing.
     */
    void remove(const K& key)
    {
        Node* n = findNode(key);
        if (n == NULL)
            XSTL_THROW(cException, EXCEPTION_OUT_OF_RANGE);
        eraseNode(n);
    }

    /**
     * @brief Remove the entry at the iterator. The iterator moves to the
     *    following entry. Other iterators stay valid.
     */
    void remove(iterator& position)
    {
        CHECK(position.m_node != NULL);
        Node* n = position.m_node;
        position.next();
        eraseNode(n);
    }

    /// Remove every entry.
    void removeAll()
    {
        Node* n = m_root;
        while (n != NULL)
        {
            if (n->m_left != NULL)
            {
                n = n->m_left;
            } else if (n->m_right != NULL)
            {
                n = n->m_right;
            } else
            {
                Node* p = n->m_parent;
                if (p != NULL)
                {
                    if (p->m_left == n)
                        p->m_left = NULL;
                    else
                        p->m_right = NULL;
                }
                delete n;
                n = p;
            }
        }
        m_root = NULL;
        m_count = 0;
    }

    /// @return The number of entries.
    uint getSize() const
    {
        return m_count;
    }

    /// @return True if there are no entries.
    bool isEmpty() const
    {
        return m_count == 0;
    }

    /// @return The keys in ascending order.
    cList<K> keys() const
    {
        cList<K> ret;
        for (const Node* n = (m_root == NULL) ? NULL : leftmost(m_root);
             n != NULL; n = successor(n))
        {
            ret.append(n->m_key);
        }
        return ret;
    }

    /// @return The first entry (end() if empty).
    iterator begin()
    {
        return iterator((m_root == NULL) ? NULL : leftmost(m_root), this);
    }
    /// @return The first entry (end() if empty).
    const_iterator begin() const
    {
        return const_iterator(
            (m_root == NULL) ? NULL : leftmost(m_root), this);
    }
    /// @return The position after the last entry.
    iterator end()
    {
        return iterator(NULL, this);
    }
    /// @return The position after the last entry.
    const_iterator end() const
    {
        return const_iterator(NULL, this);
    }

    /// @return The entry of the key, or end().
    iterator find(const K& key)
    {
        return iterator(findNode(key), this);
    }
    /// @return The entry of the key, or end().
    const_iterator find(const K& key) const
    {
        return const_iterator(findNode(key), this);
    }

    /// @return The first entry whose key is not less than 'key', or end().
    iterator lowerBound(const K& key)
    {
        return iterator(boundNode(key, false), this);
    }
    /// @return The first entry whose key is not less than 'key', or end().
    const_iterator lowerBound(const K& key) const
    {
        return const_iterator(boundNode(key, false), this);
    }
    /// @return The first entry whose key is greater than 'key', or end().
    iterator upperBound(const K& key)
    {
        return iterator(boundNode(key, true), this);
    }
    /// @return The first entry whose key is greater than 'key', or end().
    const_iterator upperBound(const K& key) const
    {
        return const_iterator(boundNode(key, true), this);
    }

private:
    /// The test-only invariant checker
    friend struct cTreeMapChecker;

    static Node* leftmost(Node* n)
    {
        while (n->m_left != NULL)
            n = n->m_left;
        return n;
    }
    static Node* rightmost(Node* n)
    {
        while (n->m_right != NULL)
            n = n->m_right;
        return n;
    }
    static const Node* successor(const Node* n)
    {
        if (n->m_right != NULL)
            return leftmost(n->m_right);
        const Node* p = n->m_parent;
        while ((p != NULL) && (n == p->m_right))
        {
            n = p;
            p = p->m_parent;
        }
        return p;
    }

    Node* findNode(const K& key) const
    {
        Less less;
        Node* n = m_root;
        while (n != NULL)
        {
            if (less(key, n->m_key))
                n = n->m_left;
            else if (less(n->m_key, key))
                n = n->m_right;
            else
                return n;
        }
        return NULL;
    }

    // Find the key or the insertion slot
    Node* findSlot(const K& key, Node*& parent, bool& left) const
    {
        Less less;
        Node* n = m_root;
        parent = NULL;
        left = false;
        while (n != NULL)
        {
            parent = n;
            if (less(key, n->m_key))
            {
                left = true;
                n = n->m_left;
            } else if (less(n->m_key, key))
            {
                left = false;
                n = n->m_right;
            } else
            {
                return n;
            }
        }
        return NULL;
    }

    Node* boundNode(const K& key, bool upper) const
    {
        Less less;
        Node* n = m_root;
        Node* best = NULL;
        while (n != NULL)
        {
            bool goLeft = upper ? less(key, n->m_key)
                                : !less(n->m_key, key);
            if (goLeft)
            {
                best = n;
                n = n->m_left;
            } else
            {
                n = n->m_right;
            }
        }
        return best;
    }

    static bool isRed(const Node* n)
    {
        return (n != NULL) && n->m_red;
    }

    void replaceChild(Node* parent, Node* oldChild, Node* newChild)
    {
        if (parent == NULL)
            m_root = newChild;
        else if (parent->m_left == oldChild)
            parent->m_left = newChild;
        else
            parent->m_right = newChild;
    }

    void rotateLeft(Node* x)
    {
        Node* y = x->m_right;
        x->m_right = y->m_left;
        if (y->m_left != NULL)
            y->m_left->m_parent = x;
        y->m_parent = x->m_parent;
        replaceChild(x->m_parent, x, y);
        y->m_left = x;
        x->m_parent = y;
    }

    void rotateRight(Node* x)
    {
        Node* y = x->m_left;
        x->m_left = y->m_right;
        if (y->m_right != NULL)
            y->m_right->m_parent = x;
        y->m_parent = x->m_parent;
        replaceChild(x->m_parent, x, y);
        y->m_right = x;
        x->m_parent = y;
    }

    void insertNode(Node* z, Node* parent, bool left)
    {
        z->m_parent = parent;
        if (parent == NULL)
            m_root = z;
        else if (left)
            parent->m_left = z;
        else
            parent->m_right = z;
        m_count++;

        // Restore the red-black properties
        while (isRed(z->m_parent))
        {
            Node* p = z->m_parent;
            Node* g = p->m_parent; // red parent is never the root
            if (p == g->m_left)
            {
                Node* u = g->m_right;
                if (isRed(u))
                {
                    p->m_red = false;
                    u->m_red = false;
                    g->m_red = true;
                    z = g;
                } else
                {
                    if (z == p->m_right)
                    {
                        z = p;
                        rotateLeft(z);
                        p = z->m_parent;
                    }
                    p->m_red = false;
                    g->m_red = true;
                    rotateRight(g);
                }
            } else
            {
                Node* u = g->m_left;
                if (isRed(u))
                {
                    p->m_red = false;
                    u->m_red = false;
                    g->m_red = true;
                    z = g;
                } else
                {
                    if (z == p->m_left)
                    {
                        z = p;
                        rotateRight(z);
                        p = z->m_parent;
                    }
                    p->m_red = false;
                    g->m_red = true;
                    rotateLeft(g);
                }
            }
        }
        m_root->m_red = false;
    }

    void transplant(Node* u, Node* v)
    {
        replaceChild(u->m_parent, u, v);
        if (v != NULL)
            v->m_parent = u->m_parent;
    }

    // Unlinks z (the other nodes are never copied or moved) and deletes it
    void eraseNode(Node* z)
    {
        Node* y = z;
        Node* x;
        Node* xParent;
        bool yRed = y->m_red;
        if (z->m_left == NULL)
        {
            x = z->m_right;
            xParent = z->m_parent;
            transplant(z, z->m_right);
        } else if (z->m_right == NULL)
        {
            x = z->m_left;
            xParent = z->m_parent;
            transplant(z, z->m_left);
        } else
        {
            y = leftmost(z->m_right);
            yRed = y->m_red;
            x = y->m_right;
            if (y->m_parent == z)
            {
                xParent = y;
            } else
            {
                xParent = y->m_parent;
                transplant(y, y->m_right);
                y->m_right = z->m_right;
                y->m_right->m_parent = y;
            }
            transplant(z, y);
            y->m_left = z->m_left;
            y->m_left->m_parent = y;
            y->m_red = z->m_red;
        }
        if (!yRed)
            eraseFixup(x, xParent);
        delete z;
        m_count--;
    }

    void eraseFixup(Node* x, Node* xParent)
    {
        while ((x != m_root) && !isRed(x))
        {
            if (x == xParent->m_left)
            {
                Node* w = xParent->m_right;
                if (isRed(w))
                {
                    w->m_red = false;
                    xParent->m_red = true;
                    rotateLeft(xParent);
                    w = xParent->m_right;
                }
                if (!isRed(w->m_left) && !isRed(w->m_right))
                {
                    w->m_red = true;
                    x = xParent;
                    xParent = x->m_parent;
                } else
                {
                    if (!isRed(w->m_right))
                    {
                        w->m_left->m_red = false;
                        w->m_red = true;
                        rotateRight(w);
                        w = xParent->m_right;
                    }
                    w->m_red = xParent->m_red;
                    xParent->m_red = false;
                    w->m_right->m_red = false;
                    rotateLeft(xParent);
                    x = m_root;
                    break;
                }
            } else
            {
                Node* w = xParent->m_left;
                if (isRed(w))
                {
                    w->m_red = false;
                    xParent->m_red = true;
                    rotateRight(xParent);
                    w = xParent->m_left;
                }
                if (!isRed(w->m_left) && !isRed(w->m_right))
                {
                    w->m_red = true;
                    x = xParent;
                    xParent = x->m_parent;
                } else
                {
                    if (!isRed(w->m_left))
                    {
                        w->m_right->m_red = false;
                        w->m_red = true;
                        rotateLeft(w);
                        w = xParent->m_left;
                    }
                    w->m_red = xParent->m_red;
                    xParent->m_red = false;
                    w->m_left->m_red = false;
                    rotateRight(xParent);
                    x = m_root;
                    break;
                }
            }
        }
        if (x != NULL)
            x->m_red = false;
    }

    static Node* cloneTree(const Node* src, Node* parent)
    {
        if (src == NULL)
            return NULL;
        Node* n = new Node(src->m_key, src->m_value);
        n->m_red = src->m_red;
        n->m_parent = parent;
        XSTL_TRY
        {
            n->m_left = cloneTree(src->m_left, n);
            n->m_right = cloneTree(src->m_right, n);
        } XSTL_CATCH_ALL
        {
            freeTree(n);
            XSTL_RETHROW;
        }
        return n;
    }

    static void freeTree(Node* n)
    {
        if (n == NULL)
            return;
        freeTree(n->m_left);
        freeTree(n->m_right);
        delete n;
    }

    Node* m_root;
    uint m_count;
};

/** @} */
#endif // __TBA_XSTL_TREEMAP_H
