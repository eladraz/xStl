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

/**
 * @file test_files.cpp
 * @brief Bounded reads, UTF-8 validation and replacement semantics.
 */
#include "xStl/types.h"
#include "xStl/os/files.h"
#include "xStl/os/file.h"
#include "xStl/os/os.h"
#include "tests.h"

namespace {
class cTestFiles : public cTestObject
{
public:
    virtual cString getName() { return XSTL_STRING("OS file helpers"); }

    virtual void test()
    {
        const cString path = cString("files-") + cString(cOS::getMonotonicNanoseconds()) + ".tmp";
        TESTS_ASSERT(cFiles::parent(path) == cFiles::absolute("."));
        TESTS_ASSERT(cFiles::relative(".", cFiles::join("a/..", path)) == path);
        TESTS_ASSERT(cFiles::base(cFiles::absolute(path)) == path);
        TESTS_ASSERT(cFiles::directory("."));
        TESTS_ASSERT(cFiles::write(path, "", false));
        cBuffer bytes;
        TESTS_ASSERT(cFiles::readBytes(path, bytes, 0) && bytes.getSize() == 0);
        TESTS_ASSERT(!cFiles::write(path, "other", false));
        const cString sample = cFiles::decode("caf\xc3\xa9 \xf0\x9f\x91\x8b");
        TESTS_ASSERT(cFiles::write(path, sample, true));
        cString text;
        TESTS_ASSERT(cFiles::read(path, text) && text == sample);
        cArray<cString> entries;
        TESTS_ASSERT(cFiles::list(".", entries));
        bool found = false;
        for (uint i = 0; i < entries.getSize(); ++i)
            if (entries[i] == path) found = true;
        TESTS_ASSERT(found);
        TESTS_ASSERT(cFile::deleteFile(path));
        {
            cFile file;
            int error;
            TESTS_ASSERT(file.tryOpen(path, cFile::CREATE | cFile::WRITE | cFile::EXCLUSIVE, error));
            const uint8 raw[] = {65, 0, 255};
            file.writeAll(raw, sizeof(raw));
        }
        TESTS_ASSERT(!cFiles::readBytes(path, bytes, 2));
        TESTS_ASSERT(cFiles::readBytes(path, bytes, 3) && bytes.getSize() == 3);
        TESTS_ASSERT(bytes[0] == 65 && bytes[1] == 0 && bytes[2] == 255);
        TESTS_ASSERT(!cFiles::read(path, text));
        TESTS_ASSERT(cFile::deleteFile(path));
    }
};
cTestFiles g_testFiles;
}
