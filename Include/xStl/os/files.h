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

#ifndef XSTL_OS_FILES_H
#define XSTL_OS_FILES_H

/**
 * @addtogroup xstl_os
 * @{
 */

/**
 * @file files.h
 * @brief Path arithmetic and replacement of text files.
 *
 * @details Paths use UTF-8 and forward slashes. Relative names depend on
 *    the process working directory. Do not change it during an operation.
 *
 * @author F9 contributors
 */
#include "xStl/types.h"
#include "xStl/data/utf16.h"
#include "xStl/data/string.h"

/// Path utilities, bounded file reads and atomic UTF-8 file publication.
class cFiles {
public:
    /**
     * @brief Decode UTF-8 into native characters. Invalid sequences become U+FFFD.
     * @param bytes UTF-8 bytes to decode.
     * @return Native text with invalid sequences replaced by U+FFFD.
     */
    static cString decode(const cNString& bytes);
    /**
     * @brief Return the normalized absolute name of @a path.
     * @param path File or directory name.
     * @return Normalized absolute path.
     */
    static cString absolute(const cString& path);
    /**
     * @brief Return the directory containing @a path.
     * @param path File or directory name.
     * @return Absolute parent directory.
     */
    static cString parent(const cString& path);
    /**
     * @brief Return the final component of @a path.
     * @param path File or directory name.
     * @return Last component of the name.
     */
    static cString base(const cString& path);
    /**
     * @brief Resolve @a path against @a dir, retaining an absolute path.
     * @param dir Base directory.
     * @param path Name to append.
     * @return Joined path, or the absolute name when already rooted.
     */
    static cString join(const cString& dir, const cString& path);
    /**
     * @brief Express @a path relative to @a dir when both have the same root.
     * @param dir Base directory.
     * @param path File or directory name.
     * @return Relative name or an absolute path on another volume.
     */
    static cString relative(const cString& dir, const cString& path);
    /**
     * @brief Return true when @a path exists.
     * @param path Name to check.
     * @return True if the name exists.
     */
    static bool exists(const cString& path);
    /**
     * @brief Return true when @a path names a directory.
     * @param path Name to check.
     * @return True if the name denotes a directory.
     */
    static bool directory(const cString& path);
    /**
     * @brief Create @a path and its parents. Return true if the directory exists.
     * @param path Directory to create.
     * @return True if the directory exists after the call.
     */
    static bool createDirectory(const cString& path);
    /**
     * @brief Read up to 16 MiB into @a data. Return false for binary or unreadable files.
     * @param path UTF-8 file to read.
     * @param data Receives the file contents.
     * @return False on an I/O error, invalid encoding, NUL or a size above 16 MiB.
     */
    static bool read(const cString& path, cString& data);
    /**
     * @brief Read binary data without text conversion.
     * @param path File to read.
     * @param bytes Receives the exact bytes, including embedded zeroes.
     * @param limit Maximum accepted size in bytes, checked before allocation.
     * @return False on failure or when the file exceeds the limit.
     */
    static bool readBytes(const cString& path, cBuffer& bytes, uint limit = 16 * 1024 * 1024);
    /**
     * @brief Publish @a data atomically. Existing files require @a force.
     * @param path Destination name.
     * @param data Text to encode as UTF-8.
     * @param force Allow replacement of an existing file.
     * @return True if the file was published.
     */
    static bool write(const cString& path, const cString& data, bool force);
    /**
     * @brief Append immediate entry names to @a names. Return false on error.
     * @param path Directory to enumerate.
     * @param names Receives each entry except dot and dot-dot.
     * @return True if the directory could be read.
     */
    static bool list(const cString& path, cArray<cString>& names);
};

/** @} */
#endif // XSTL_OS_FILES_H
