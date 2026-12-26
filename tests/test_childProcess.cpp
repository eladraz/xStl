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
#ifndef _WIN32
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <time.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#define EXPECT(x) do { if (!(x)) return __LINE__; } while (0)
int main()
{
    cBuffer req(4), reply;
    req[0]=0; req[1]=255; req[2]=0; req[3]=42;
    cChildProcess child;
    EXPECT(!child.start("../childProcessWorker"));
    EXPECT(!child.start("nonexistent-child-process"));
#ifndef _WIN32
    EXPECT(setenv("XSTL_CHILD_TEST_SECRET", "secret", 1) == 0);
    int descriptor = open("/dev/null", O_RDONLY);
    EXPECT(descriptor >= 0 && dup2(descriptor, 78) == 78); close(descriptor);
    EXPECT(child.start("childProcessWorker"));
    cBuffer probe(1); probe[0] = 4;
    EXPECT(child.exchange(probe, reply, 2000));
    EXPECT(reply.getSize() == 2 && reply[0] == 0 && reply[1] == 0);
    close(78); unsetenv("XSTL_CHILD_TEST_SECRET");
#else
    EXPECT(child.start("childProcessWorker"));
#endif
    EXPECT(child.exchange(req, reply, 2000));
    EXPECT(reply.getSize() == 4 && reply[1] == 255 && reply[2] == 0 && reply[3] == 42);
    req.changeSize(0); EXPECT(child.exchange(req, reply, 2000)); EXPECT(reply.getSize() == 0);
    req.changeSize(1024*1024); req[0]=0; req[req.getSize()-1]=77;
    EXPECT(child.exchange(req, reply, 5000));
    EXPECT(reply.getSize()==req.getSize() && reply[reply.getSize()-1]==77);
    req.changeSize(1); req[0]=1;
    uint64 before = cOS::getTickMilliseconds();
    EXPECT(!child.exchange(req, reply, 50));
    EXPECT(cOS::getTickMilliseconds() - before < 2000);
    EXPECT(!child.exchange(req, reply, 50));
    EXPECT(child.start("childProcessWorker"));
    req[0]=2; EXPECT(!child.exchange(req, reply, 2000));
    EXPECT(child.start("childProcessWorker"));
    req[0]=3; EXPECT(!child.exchange(req, reply, 2000));
    EXPECT(child.start("childProcessWorker"));
    req.changeSize(1024*1024+1); EXPECT(!child.exchange(req, reply, 2000));
    EXPECT(child.start("childProcessWorker"));
    child.stop(); child.stop();
    { cChildProcess scoped; EXPECT(scoped.start("childProcessWorker")); }
#ifndef _WIN32
    int status; EXPECT(waitpid(-1, &status, WNOHANG) == -1 && errno == ECHILD);
#endif
    return 0;
}
