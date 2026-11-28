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

#ifndef __TBA_STL_UTILS_MOVE_H
#define __TBA_STL_UTILS_MOVE_H

/**
 * @addtogroup xstl_utils
 * @{
 */

/**
 * @file move.h
 * @brief Move semantics helpers (C++11 only) and a tagged placement new.
 *
 * @details Everything except cPlacementTag is available only when
 *    XSTL_HAS_CXX11 is defined. The code that uses these helpers falls back
 *    to copying under C++98 (see XSTL_MOVE_OR_COPY).
 */

#include "xStl/types.h"
#include <stddef.h>

/**
 * Tag for the placement operator new/delete below. Using a private tag instead
 * of the global ::operator new(size_t, void*) avoids a dependency on <new> and
 * collisions with other placement-new definitions.
 */
struct cPlacementTag {};

inline void* operator new(size_t, void* where, const cPlacementTag&) throw()
{
    return where;
}

inline void operator delete(void*, void*, const cPlacementTag&) throw()
{
}

#ifdef XSTL_HAS_CXX11

/// Strip the reference from a type
template <class T> struct cRemoveReference      { typedef T type; };
template <class T> struct cRemoveReference<T&>  { typedef T type; };
template <class T> struct cRemoveReference<T&&> { typedef T type; };

/// Cast an object into an rvalue reference (like the standard move)
template <class T>
inline typename cRemoveReference<T>::type&& t_move(T&& object) noexcept
{
    return static_cast<typename cRemoveReference<T>::type&&>(object);
}

/// Perfect forwarding of an lvalue (like the standard forward)
template <class T>
inline T&& t_forward(typename cRemoveReference<T>::type& object) noexcept
{
    return static_cast<T&&>(object);
}

/// Perfect forwarding of an rvalue (like the standard forward)
template <class T>
inline T&& t_forward(typename cRemoveReference<T>::type&& object) noexcept
{
    return static_cast<T&&>(object);
}

/// Move under C++11, plain copy under C++98
#define XSTL_MOVE_OR_COPY(x) t_move(x)

#else
#define XSTL_MOVE_OR_COPY(x) (x)
#endif // XSTL_HAS_CXX11

/**
 * @}
 */

#endif // __TBA_STL_UTILS_MOVE_H
