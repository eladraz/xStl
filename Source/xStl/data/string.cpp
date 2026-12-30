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
 * string.cpp
 *
 * Implementation file.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/os/os.h"
#include "xStl/except/assert.h"
#include "xStl/except/trace.h"
#include "xStl/except/exception.h"
#include "xStl/data/string.h"
#include "xStl/data/array.h"
#include "xStl/data/list.h"
#include "xStl/utils/algorithm.h"


// The default strip in the xStl project
#ifndef XSTL_UNIQUE_STRIP
    // The string "-" which indicate that the number is negative
    const character* cString::m_stringNegativeInteger = XSTL_STRING("-");
    // The strip for different bases. Uses the 10 digit characters, 26 letters
    // of
    // the alphabet in the English language and 12 characters for Indian
    // characters
    const character* cString::m_baseStrip = XSTL_STRING("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()-+");
#endif

cString::cString(const character* string /* = NULL*/,
                 uint             optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(0)
{
    if (string == NULL || *string == 0)
    {
        // A null buffer encodes the default page size only.
        if (optMem != DefaultStringPage) createEmptyString(optMem);
    } else
    {
        // Construct a string and copy data
        m_stringLength = cChar::getStrlen(string);
        m_buffer = new cStringBuffer(m_stringLength + 1, optMem);

        // Copy the string
        cOS::memcpy(m_buffer->getBuffer(), string, m_stringLength * sizeof(character));
        // Add the null terminate string
        (*m_buffer)[m_stringLength] = cChar::getNullCharacter();
    }
}

#ifdef XSTL_UNICODE
cString::cString(const char* string,
                 uint        optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(0)
{
    if (string == NULL || *string == 0)
    {
        // A null buffer encodes the default page size only.
        if (optMem != DefaultStringPage) createEmptyString(optMem);
    } else
    {
        // Construct a string and copy data
        m_stringLength = (uint)strlen(string);
        m_buffer = new cStringBuffer(m_stringLength + 1, optMem);

        // Copy the string
        for (uint i = 0; i < m_stringLength; i++)
        {
            m_buffer->getBuffer()[i] = (character) (unsigned char) string[i];
        }
        // Add the null terminate string
        (*m_buffer)[m_stringLength] = cChar::getNullCharacter();
    }
}

cSArray<char> cString::getASCIIstring() const
{
    uint newLen = length() + 1;
    cSArray<char> ret(newLen);
    cChar::convert2Ascii(ret.getBuffer(), newLen, getBuffer());
    return ret;
}
#else
// XSTL_UNICODE is not defined, not the unicode version of xStl

cSArray<char> cString::getASCIIstring() const
{
    uint newLen = length() + 1;
    cSArray<char> ret(newLen);
    // Copy all data including the null-terminating character
    cOS::memcpy(ret.getBuffer(), getBuffer(), newLen);
    return ret;
}
#endif // XSTL_UNICODE


cSArray<unichar> cString::getUnicodeString() const
{
    uint newLen = length() + 1;
    cSArray<unichar> ret(newLen);

    #ifdef XSTL_UNICODE
        cOS::memcpy(ret.getBuffer(), getBuffer(), newLen * sizeof(unichar));
    #else
        const char* buffer = getBuffer();
        uint length = (newLen - 1);
        for (uint i = 0; i < length; i++)
        {
            ret[i] = buffer[i];
        }
        // Add unicode null-terminate char
        ret[length] = 0;
    #endif

    return ret;
}


cString::cString(Allocation, uint length, uint optMem) :
    m_buffer(NULL),
    m_stringLength(length)
{
    if (length == MAX_UINT)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
    m_buffer = new cStringBuffer(length + 1, optMem);
    (*m_buffer)[length] = cChar::getNullCharacter();
}

cString::cString(const character ch,
                 uint            optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(ch != cChar::getNullCharacter() ? 1 : 0)
{
    m_buffer = new cStringBuffer(m_stringLength + 1, optMem);
    (*m_buffer)[0] = ch;
    (*m_buffer)[m_stringLength] = cChar::getNullCharacter();
}

#ifdef XSTL_UNICODE
cString::cString(const char ch,
                 uint       optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(ch != 0 ? 1 : 0)
{
    ASSERT(ch != cChar::getNullCharacter());
    m_buffer = new cStringBuffer(m_stringLength + 1, optMem);
    (*m_buffer)[0] = (character)(unsigned char)ch;
    (*m_buffer)[m_stringLength] = cChar::getNullCharacter();
}
#endif

// Buffer is cString's private buffer type, which only its members can name
template<class Buffer, class Number>
static Buffer* formatNumber(Number value, bool negative, uint base,
                            uint optMem, uint& length)
{
    CHECK_MSG((base >= 2) && (base < cChar::getStrlen(cString::m_baseStrip)),
              XSTL_STRING("cString: Invalid base for the conversion operation."));

    // Base two needs at most one character per bit.
    character digits[sizeof(Number) * 8 + 1];
    character* end = digits + sizeof(Number) * 8;
    character* first = end;
    *end = cChar::getNullCharacter();
    do
    {
        *--first = cString::m_baseStrip[value % base];
        value /= base;
    } while (value);
    length = (uint)(end - first);
    if (!negative)
        return new Buffer(first, length + 1, optMem);

    // The sign may contain multiple characters in a custom digit strip.
    const uint sign = cChar::getStrlen(cString::m_stringNegativeInteger);
    if (sign > MAX_UINT - 1 - length)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
    Buffer* result = new Buffer(sign + length + 1, optMem);
    cOS::memcpy(result->getBuffer(), cString::m_stringNegativeInteger, sign * sizeof(character));
    cOS::memcpy(result->getBuffer() + sign, first, (length + 1) * sizeof(character));
    length += sign;
    return result;
}

cString::cString(const int32 number,
                 uint        base   /* = DefaultStringBase*/,
                 uint        optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(0)
{
    // Unsigned subtraction also handles the most negative signed value.
    uint32 magnitude = (uint32)number;
    if (number < 0)
        magnitude = 0 - magnitude;
    m_buffer = formatNumber<cStringBuffer>(magnitude, number < 0, base, optMem, m_stringLength);
}

cString::cString(const uint32 number,
                 uint        base   /* = DefaultStringBase*/,
                 uint        optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(0)
{
    m_buffer = formatNumber<cStringBuffer>(number, false, base, optMem, m_stringLength);
}

cString::cString(const int64 number,
                 uint        base   /* = DefaultStringBase*/,
                 uint        optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(0)
{
    // Unsigned subtraction also handles the most negative signed value.
    uint64 magnitude = (uint64)number;
    if (number < 0)
        magnitude = 0 - magnitude;
    m_buffer = formatNumber<cStringBuffer>(magnitude, number < 0, base, optMem, m_stringLength);
}

cString::cString(const uint64 number,
                 uint        base   /* = DefaultStringBase*/,
                 uint        optMem /* = DefaultStringPage*/) :
    m_buffer(NULL),
    m_stringLength(0)
{
    m_buffer = formatNumber<cStringBuffer>(number, false, base, optMem, m_stringLength);
}

cString::cString(const cString& other) :
    m_buffer(NULL),
    m_stringLength(0)
{
    // Share or copy the string
    m_buffer = share(other.m_buffer, other.m_stringLength);
    // Copy the string length
    m_stringLength = other.m_stringLength;
}

void cString::createEmptyString(uint optMem)
{
    // Assert memory loss
    ASSERT(m_buffer == NULL);
    // Reset string length
    m_stringLength = 0;
    // Create a buffer to hold the null-terminating character
    m_buffer = new cStringBuffer(1, optMem);
    // Puts the null-terminating character
    (*m_buffer)[0] = cChar::getNullCharacter();
}

cString::~cString()
{
    // Assertion for the usage in the cString object
    ASSERT(cChar::getStrlen(static_cast<const cString&>(*this).getBuffer()) == m_stringLength);

    // Destroy the memory allocated.
    release(m_buffer);
}

cString::cStringBuffer* cString::share(cStringBuffer* buffer, uint length)
{
    if (buffer == NULL) return NULL;
    if (buffer->m_isWritable)
    {
        // Copy the characters and the terminator, not the reserved room
        return new cStringBuffer(buffer->getBuffer(), length + 1,
                                 buffer->getPageSize());
    }
    cAtomic::addFetch(&buffer->m_references, (counter_t)1);
    return buffer;
}

void cString::makePrivate(uint size, bool keepShared)
{
    if (m_buffer != NULL && cAtomic::load(&m_buffer->m_references) == 1)
        return;

    const uint total = t_max(size, m_stringLength + 1);
    cStringBuffer* copy = new cStringBuffer(total,
        m_buffer == NULL ? (uint)DefaultStringPage : m_buffer->getPageSize());
    // The const getBuffer(): the characters are only read
    cOS::memcpy(copy->getBuffer(),
                static_cast<const cString&>(*this).getBuffer(),
                (m_stringLength + 1) * sizeof(character));
    if (keepShared)
    {
        // A writer gets zeros past the string, as it does from a buffer which
        // grows within its allocation
        memset(copy->getBuffer() + m_stringLength + 1, 0,
                    (total - m_stringLength - 1) * sizeof(character));
        copy->m_previous = m_buffer;
    }
    else
    {
        release(m_buffer);
    }
    m_buffer = copy;
}

void cString::endWrite()
{
    m_buffer->m_isWritable = false;
    release(m_buffer->m_previous);
    m_buffer->m_previous = NULL;
}

cString cString::mid(uint index, int size) const
{
    // In case the size is negative...
    if (size <= 0) return cString();

    return part(index, index + size);
}

cString cString::part(uint index1, uint index2) const
{
    if (index2 > m_stringLength) index2 = m_stringLength;
    if (index1 >= index2) return cString();

    uint size = index2 - index1;
    cString ret(SizedBuffer, size, m_buffer->getPageSize());
    cOS::memcpy(ret.m_buffer->getBuffer(), getBuffer() + index1, size * sizeof(character));
    return ret;
}

cString cString::left(int size) const
{
    if (size <= 0) return cString();

    return part(0, size);
}

cString cString::right(int size) const
{
    cString ret;

    if (size > (int)length())
    {
        size = (int)length();
    }
    if (size <= 0)
    {
        return cString();
    }

    /* Create the return string */
    /* Copy the array */
    return cString(m_buffer->getBuffer() + length() - size, m_buffer->getPageSize());
}

void cString::concat(const cString& other)
{
    if (other.m_stringLength == 0) return;
    if (this == &other)
    {
        // Resizing the destination discards its terminator. Preserve the
        // source, including its terminator, before changing either size.
        const cString source(other);
        concat(source);
        return;
    }
    const uint added = other.m_stringLength;
    if (added > MAX_UINT - 1 - m_stringLength)
        XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);

    // Both lengths are known: size the buffer once and overwrite the old
    // terminator with the characters and the terminator of 'other'.
    makePrivate(m_stringLength + added + 1, false);
    m_buffer->changeSize(m_stringLength + added + 1);
    cOS::memcpy(m_buffer->getBuffer() + m_stringLength,
                other.m_buffer->getBuffer(),
                (added + 1) * sizeof(character));
    m_stringLength += added;
    endWrite();
}

cString::CompareType cString::compare(const character* other) const
{
    // Compare string
    int ret = cChar::strcmp(getBuffer(), other);

    // Translate comparing.
    if (ret < 0)
        return cString::LowerThan;
    if (ret >= 1)
        return cString::GreaterThan;

    return cString::EqualTo;
}

cString::CompareType cString::compare(const cString& other) const
{
    return compare(other.getBuffer());
}

cString::CompareType cString::icompare(const character* other) const
{
    // Compare string
    int ret = cChar::stricmp(getBuffer(), other);

    // Translate comparing.
    if (ret < 0)
        return cString::LowerThan;
    if (ret >= 1)
        return cString::GreaterThan;

    return cString::EqualTo;
}

cString::CompareType cString::icompare(const cString& other) const
{
    return icompare(other.getBuffer());
}

cString& cString::makeUpper()
{
    // length() scans for the terminator: take it once, not per character
    const uint size = length();
    if (size != 0) makePrivate(0, false);
    for (uint i = 0; i < size; i++)
    {
        (*m_buffer)[i] = cChar::getUppercase((*m_buffer)[i]);
    }

    return *this;
}

cString& cString::makeLower()
{
    // length() scans for the terminator: take it once, not per character
    const uint size = length();
    if (size != 0) makePrivate(0, false);
    for (uint i = 0; i < size; i++)
    {
        (*m_buffer)[i] = cChar::getLowercase((*m_buffer)[i]);
    }

    return *this;
}

cString& cString::trim()
{
    uint size = length();

    if (size == 0)
        return *this;

    /* Trim all the spaces at the beginning */
    uint index = 0, i;
    while ((index < length()) && (cChar::isBlank(m_buffer->getBuffer()[index])))
    {
        index++;
    }

    size-=index;

    /* Find the end position */
    i = length() - 1;
    while ((i >= index) && (cChar::isBlank(m_buffer->getBuffer()[i])))
    {
        i--;
        size--;
    }

    /* Copy the new string */
    if ((index > 0) || (size < length()))
    {
        *this = this->mid(index, (int)size);
    }

    return *this;
}

cString& cString::trimAllSpaces()
{
    // Remove beginning and ending characters.
    trim();

    bool firstSpace = true; // Is this the first space character
    uint len = length(); // The length of this string
    cString ret;         // A temporary object

    for (uint i = 0; i < len; i++)
    {
        if (cChar::isBlank((*m_buffer)[i]))
        {
            if (firstSpace)
            {
                firstSpace = false;
                ret+= (*m_buffer)[i];
            }
        } else
        {
            ret+= (*m_buffer)[i];
            firstSpace = true;
        }
    }

    // Copy the result
    return *this = ret;
}

uint cString::find(const cString& string, uint startIndex /* = 0 */) const
{
    uint i  = startIndex;
    uint ln = m_stringLength;
    uint on = string.m_stringLength;

    // In case of empty string. Always match, but not past the end.
    if (on == 0)
    {
        return (startIndex > ln) ? ln : startIndex;
    }

    // If this string doesn't have at least the number of characters 'string'
    // has, the search will probably fail. Returns the length of this string.
    if (ln < on)
        return ln;

    const character* text = getBuffer();
    const character* needle = string.getBuffer();
    while (i <= ln - on)
    {
        /* Try to find a match */
        if (text[i] == needle[0])
        {
            /* Scan the rest of the string */
            uint j;
            for (j = i + 1;
                 (j < i + on && needle[j - i] == text[j]);
                 j++)
            {
                /* Match is ok */
            }
            if (j == i + on)
                return i;
        }
        i++;
    }

    return ln;
}

uint cString::rfind(const cString& string,
                    uint startIndex) const
{
    uint i  = startIndex;
    uint ln = m_stringLength;
    uint on = string.m_stringLength;

    // In case of empty string. Always match, clamped to the string.
    if (on == 0)
    {
        return (startIndex > ln) ? ln : startIndex;
    }

    // If the current string is empty, search failed.
    if (ln == 0)
        return 0;

    // If this string doesn't have at least the number of characters 'string'
    // has, the search will probably fail. Returns the length of this string.
    if (ln < on)
        return ln;

    // Set the position to the end of the string
    if (i >= ln - on)
        i = ln - on;

    bool shouldExit = false;
    do
    {
        /* Try to find a match */
        if (m_buffer->getBuffer()[i] == string.m_buffer->getBuffer()[0])
        {
            /* Scan the rest of the string */
            uint j;
            for (j = i + 1;
                 ((j < ln) && (j < i + on) && (string.m_buffer->getBuffer()[j - i] == m_buffer->getBuffer()[j]));
                 j++)
            {
                /* Match is ok */
            }
            if (j == i + on)
                return i;
        }
        // Since i is uint...
        if (i == 0)
            shouldExit = true;
        else
            i--;
    } while (!shouldExit);

    return ln;
}

cString& cString::replace(const cString& findString,
                          const cString& replaceString)
{
    const uint needle = findString.m_stringLength;
    const uint replacement = replaceString.m_stringLength;
    if (!needle || &findString == &replaceString)
        return *this;

    const uint first = find(findString);
    if (first == m_stringLength)
        return *this;

    // Count non-overlapping matches before allocating. Keep the source
    // intact until the last copy, since either argument may alias *this.
    uint size = m_stringLength;
    if (needle != replacement)
    {
        uint count = 0;
        for (uint pos = first; pos != m_stringLength; pos = find(findString, pos + needle))
            ++count;
        size -= count * needle;
        if (replacement > (MAX_UINT - 1 - size) / count)
            XSTL_THROW(cException, EXCEPTION_OUT_OF_MEM);
        size += count * replacement;
    }

    cString result(SizedBuffer, size, m_buffer->getPageSize());
    character* dest = result.m_buffer->getBuffer();
    const character* text = m_buffer->getBuffer();
    uint from = 0;
    for (uint pos = first; pos != m_stringLength; pos = find(findString, from))
    {
        if (pos != from)
        {
            cOS::memcpy(dest, text + from, (pos - from) * sizeof(character));
            dest += pos - from;
        }
        if (replacement)
        {
            cOS::memcpy(dest, replaceString.getBuffer(), replacement * sizeof(character));
            dest += replacement;
        }
        from = pos + needle;
    }
    if (from < m_stringLength)
        cOS::memcpy(dest, text + from, (m_stringLength - from) * sizeof(character));

    t_swap(m_buffer, result.m_buffer);
    t_swap(m_stringLength, result.m_stringLength);
    return *this;
}

cList<cString> cString::split(const cString& divider) const
{
    cList<cString> ret;

    const uint step = divider.m_stringLength;
    uint index = step ? find(divider) : m_stringLength;
    if (index == m_stringLength)
    {
        ret.append(*this);
        return ret;
    }

    uint from = 0;
    while (index != m_stringLength)
    {
        ret.append(part(from, index));
        from = index + step;
        index = find(divider, from);
    }
    ret.append(part(from, m_stringLength));
    return ret;
}

character* cString::getBuffer(const uint lockSize /* = 0*/)
{
    makePrivate(lockSize, true);
    if (lockSize > m_buffer->getSize())
    {
        /* Put some more free size in the buffer */
        m_buffer->changeSize(lockSize);
    }
    m_buffer->m_isWritable = true;
    return m_buffer->getBuffer();
}

void cString::rearrangeStringVector()
{
    if (m_buffer == NULL) return;
    // Calculate the length of the new string.
    m_stringLength = cChar::getStrlen(m_buffer->getBuffer());
    // Nobody wrote into a shared buffer, and its size is not this string's
    if (cAtomic::load(&m_buffer->m_references) != 1) return;
    // Delete all unnecessary space
    m_buffer->changeSize(m_stringLength + 1);
    endWrite();
}

cString cString::dup(const cString& object, uint number)
{
    cString ret;
    for (uint i = 0; i < number; i++)
    {
        ret+= object;
    }

    return ret;
}

cString cString::pad(const cString& object,
                     uint number,
                     character padding)
{
    const uint size = object.m_stringLength;
    if (size >= number || padding == cChar::getNullCharacter())
        return object;

    cString result(SizedBuffer, number, object.m_buffer == NULL ?
                   (uint)DefaultStringPage : object.m_buffer->getPageSize());
    character* dest = result.m_buffer->getBuffer();
    cOS::memcpy(dest, object.getBuffer(), size * sizeof(character));
    for (uint i = size; i < number; ++i)
        dest[i] = padding;
    return result;
}

cString & cString::operator = (const cString& other)
{
    if (this != &other)
    {
        // Take the new buffer first so an allocation failure leaves this
        // object intact.
        cStringBuffer* next = share(other.m_buffer, other.m_stringLength);
        release(m_buffer);
        m_buffer = next;
        m_stringLength = other.m_stringLength;
    }
    return *this;
}

cString & cString::operator = (const character* other)
{
    // Using the cString assignment operator
    *this = cString(other);
    return *this;
}

bool cString::operator < (const cString& other) const
{
    return (icompare(other) == cString::LowerThan);
}

cString & cString::operator += (const cString& other)
{
    concat(other);
    return *this;
}

cString & cString::operator += (const character* string)
{
    return (*this)+= cString(string);
}

cString & cString::operator += (const character ch)
{
    if (ch == cChar::getNullCharacter())
    {
        // Are you sure?!
        // This could cause serious damage
        ASSERT_FAIL(XSTL_STRING("cString+\\0 are you sure?!"));
        // Safety for release versions
        return *this;
    }

    // Fast insert character. Place it at the string's end, not at the end of a
    // buffer which may have reserved room.
    makePrivate(m_stringLength + 2, false);
    m_buffer->changeSize(m_stringLength + 2, true);
    (*m_buffer)[m_stringLength + 1] = cChar::getNullCharacter();
    (*m_buffer)[m_stringLength] = ch;

    // Change string length...
    m_stringLength++;
    endWrite();

    return *this;
}

cString cString::operator + (const cString& other) const
{
    // Return the local itself: the reference returned by += would be copied
    cString result(*this);
    result += other;
    return result;
}

cString cString::operator + (const character* string) const
{
    return *this + cString(string);
}

cString cString::operator + (const character ch) const
{
    if (ch == cChar::getNullCharacter())
    {
        // Are you sure?!
        // This could cause serious damage
        ASSERT_FAIL(XSTL_STRING("cString+\\0 are you sure?!"));
        // Safety for release versions
        return *this;
    }

    cString result(*this);
    result += ch;
    return result;
}


character& cString::operator[] (const int index)
{
    // The reference can be written
    makePrivate(0, true);
    ASSERT(index >= 0);
    ASSERT(index <= (int)m_buffer->getSize());
    character& ret = (*m_buffer)[index];
    m_buffer->m_isWritable = true;
    return ret;
}

bool cString::isValid() const
{
    return true;
}

void cString::deserialize(basicInput& inputStream)
{
    *this = inputStream.readUnicodeNullString();
}

void cString::serialize(basicOutput& outputStream) const
{
    outputStream.writeUnicodeNullString(*this);
}
