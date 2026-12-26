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
 * @file sandboxWorker.cpp
 * @brief Probe restrictions inside a sandbox worker.
 * @author Elad Raz
 */

#include "xStl/os/sandboxProcess.h"
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <errno.h>
#else
#include <windows.h>
#endif

namespace
{
    uint8 probe()
    {
#ifdef _WIN32
        void* code = VirtualAlloc(NULL, 4096, MEM_RESERVE|MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        if (code) VirtualFree(code, 0, MEM_RELEASE);
        return code == NULL ? 42 : 1;
#else
        int fd = open(XSTL_FIXTURE, O_RDONLY);
        if (fd >= 0) { close(fd); return 1; }
        if (errno != EACCES && errno != EPERM) return 2;
        int sock = socket(AF_INET, SOCK_STREAM, 0);
        if (sock >= 0)
        {
            struct sockaddr_in address = {};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            address.sin_port = htons(1);
            int result = connect(sock, (struct sockaddr*)&address, sizeof(address));
            int error = errno;
            close(sock);
            if (!result || (error != EACCES && error != EPERM)) return 3;
        }
        else if (errno != EPERM && errno != EACCES) return 4;
        pid_t child = fork();
        if (!child) _exit(1);
        if (child > 0) { waitpid(child, NULL, 0); return 5; }
        if (errno != EPERM && errno != EAGAIN && errno != EACCES) return 6;
        void* code = mmap(NULL, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANON, -1, 0);
        if (code != MAP_FAILED) { munmap(code, 4096); return 7; }
#ifdef __linux__
        const uint32 bytes = 512U * 1024 * 1024;
        void* memory = mmap(NULL, bytes, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANON, -1, 0);
        if (memory != MAP_FAILED) { munmap(memory, bytes); return 8; }
        if (errno != ENOMEM) return 9;
#endif
        return 42;
#endif
    }
}

int main()
{
    if (!cSandboxProcess::enter()) return 1;
    cBuffer message;
    while (cChildProcess::receive(message))
    {
        if (message.getSize() == 1 && message[0] == 1)
            message[0] = probe();
        else if (message.getSize() == 1 && message[0] == 2)
        {
            volatile uint32 counter = 0;
            for (;;) ++counter;
        }
        if (!cChildProcess::respond(message)) return 2;
    }
    return 0;
}
