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

#include "xStl/os/childProcess.h"
#include "xStl/os/os.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#endif
int main()
{
    cBuffer request;
    while (cChildProcess::receive(request)) {
        if (request.getSize() && request[0] == 1) { cOS::sleepMillisecond(10000); return 0; }
        if (request.getSize() && request[0] == 2) return 0;
#ifndef _WIN32
        if (request.getSize() && request[0] == 4) {
            cBuffer result(2);
            result[0] = getenv("XSTL_CHILD_TEST_SECRET") ? 1 : 0;
            result[1] = fcntl(78, F_GETFD) == -1 ? 0 : 1;
            if (!cChildProcess::respond(result)) return 1;
            continue;
        }
#endif
        if (request.getSize() && request[0] == 3) {
            const unsigned char bad[] = { 0, 0x10, 0, 1 };
#ifdef _WIN32
            DWORD written;
            WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), bad, sizeof(bad), &written, NULL);
#else
            write(1, bad, sizeof(bad));
#endif
            return 0;
        }
        if (!cChildProcess::respond(request)) return 1;
    }
    return 0;
}
