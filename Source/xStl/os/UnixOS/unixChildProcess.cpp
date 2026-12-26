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
 * @file unixChildProcess.cpp
 * @brief Unix implementation of the cChildProcess message channel.
 *
 * @details A socket pair connects the parent to the worker's standard
 *    input and output. The parent uses nonblocking I/O and poll() to
 *    enforce the exchange deadline. Worker operations are blocking.
 *
 * @author Elad Raz
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "xStl/os/childProcess.h"
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <poll.h>
#include <spawn.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#if defined(__linux__) && defined(__GLIBC__)
#include <features.h>
#if __GLIBC_PREREQ(2, 34)
#define XSTL_HAVE_SPAWN_CLOSEFROM
#endif
#endif
#if defined(__linux__) && !defined(XSTL_HAVE_SPAWN_CLOSEFROM)
#include <dirent.h>
#endif
namespace {
const unsigned int MAX_FRAME = 1024 * 1024;

bool socketOptions(int fd)
{
#ifdef SO_NOSIGPIPE
    int one = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one))) return false;
#endif
    return true;
}
ssize_t safeSend(int fd, const void* p, size_t n)
{
#ifdef MSG_NOSIGNAL
    return send(fd, p, n, MSG_NOSIGNAL);
#else
    return send(fd, p, n, 0);
#endif
}
long long milliseconds()
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return -1;
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
// A short transfer or an interrupted wait consumes part of the same
// budget. Recompute time left from the absolute monotonic deadline.
// A negative deadline selects the blocking worker side of the channel.
bool transfer(int fd, void* ptr, size_t size, bool writing, long long deadline)
{
    unsigned char* p = (unsigned char*)ptr;
    while (size) {
        if (deadline >= 0) {
            long long now = milliseconds();
            if (now < 0 || now >= deadline) return false;
            long long left = deadline - now;
            struct pollfd item = {fd, (short)(writing ? POLLOUT : POLLIN), 0};
            int r = poll(&item, 1, left > INT_MAX ? INT_MAX : (int)left);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0 || (item.revents & (POLLERR | POLLNVAL))) return false;
        }
        ssize_t n = writing ? safeSend(fd, p, size) : read(fd, p, size);
        if (n < 0 && (errno == EINTR || (deadline >= 0 && (errno == EAGAIN || errno == EWOULDBLOCK)))) continue;
        if (n <= 0) return false;
        p += n; size -= n;
    }
    return true;
}
bool sendFrame(int fd, const cBuffer& data, long long deadline)
{
    uint n = data.getSize();
    if (n > MAX_FRAME) return false;
    unsigned char h[4] = {(unsigned char)(n >> 24), (unsigned char)(n >> 16),
                          (unsigned char)(n >> 8), (unsigned char)n};
    return transfer(fd, h, 4, true, deadline) &&
           transfer(fd, data.getBuffer(), n, true, deadline);
}
// Check the advertised size before allocating. Commit a frame only once
// both the length prefix and all payload bytes have arrived.
bool readFrame(int fd, cBuffer& data, long long deadline)
{
    unsigned char h[4];
    if (!transfer(fd, h, 4, false, deadline)) return false;
    unsigned int n = ((unsigned int)h[0] << 24) | ((unsigned int)h[1] << 16) |
                     ((unsigned int)h[2] << 8) | h[3];
    if (n > MAX_FRAME) return false;
    cBuffer temp(n);
    if (!transfer(fd, temp.getBuffer(), n, false, deadline)) return false;
    data = temp;
    return true;
}
// Resolve a single file name against the executable directory so the
// caller's working directory and PATH cannot change the chosen worker.
bool siblingPath(const cString& name, char* path, size_t cap)
{
    if (!name.length() || name.length() > 255) return false;
    char filename[256];
    const character* chars = name.getBuffer();
    for (uint i = 0; i < name.length(); ++i) {
        unsigned long c = (unsigned long)chars[i];
        if (c < 33 || c > 126 || c == '/' || c == '\\') return false;
        filename[i] = (char)c;
    }
    filename[name.length()] = 0;
    if (!strcmp(filename, ".") || !strcmp(filename, "..")) return false;
    char executable[PATH_MAX];
#ifdef __APPLE__
    uint32_t length = sizeof(executable);
    char raw[PATH_MAX];
    if (_NSGetExecutablePath(raw, &length) || !realpath(raw, executable)) return false;
#else
    ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable)-1);
    if (length <= 0 || (size_t)length >= sizeof(executable)-1) return false;
    executable[length] = 0;
#endif
    char* slash = strrchr(executable, '/');
    if (!slash) return false;
    size_t dir = slash - executable + 1, len = strlen(filename);
    if (dir + len + 1 > cap) return false;
    memcpy(path, executable, dir); memcpy(path + dir, filename, len + 1);
    return true;
}
}
cChildProcess::cChildProcess() : m_fd(-1), m_pid(-1) {}
cChildProcess::~cChildProcess() { stop(); }
bool cChildProcess::start(const cString& siblingName)
{
    stop();
    char path[PATH_MAX];
    if (!siblingPath(siblingName, path, sizeof(path))) return false;
    int sockets[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets)) return false;
    // Move descriptors away from stdio before creating spawn file actions.
    int a = fcntl(sockets[0], F_DUPFD, 3);
    int b = fcntl(sockets[1], F_DUPFD, 3);
    close(sockets[0]); close(sockets[1]);
    if (a < 0 || b < 0) { if (a >= 0) close(a); if (b >= 0) close(b); return false; }
    if (fcntl(a, F_SETFD, FD_CLOEXEC) || fcntl(b, F_SETFD, FD_CLOEXEC) ||
        !socketOptions(a) || !socketOptions(b)) { close(a); close(b); return false; }
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) { close(a); close(b); return false; }
    bool ok = !posix_spawn_file_actions_adddup2(&actions, b, STDIN_FILENO) &&
              !posix_spawn_file_actions_adddup2(&actions, b, STDOUT_FILENO) &&
              !posix_spawn_file_actions_addclose(&actions, a) &&
              !posix_spawn_file_actions_addclose(&actions, b);
    posix_spawnattr_t attrs;
    if (posix_spawnattr_init(&attrs)) { posix_spawn_file_actions_destroy(&actions); close(a); close(b); return false; }
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    if (ok && posix_spawnattr_setflags(&attrs, POSIX_SPAWN_CLOEXEC_DEFAULT)) ok = false;
#endif
#ifdef XSTL_HAVE_SPAWN_CLOSEFROM
    if (ok && posix_spawn_file_actions_addclosefrom_np(&actions, 3)) ok = false;
#elif defined(__linux__)
    // Older libc has no spawn closefrom action. Snapshot open descriptors.
    // Concurrent descriptor creators must use O_CLOEXEC on these systems.
    DIR* descriptors = opendir("/proc/self/fd");
    if (!descriptors) ok = false;
    while (ok) {
        errno = 0;
        struct dirent* entry = readdir(descriptors);
        if (!entry) { if (errno) ok = false; break; }
        char* end = NULL;
        long fd = strtol(entry->d_name, &end, 10);
        if (*end || fd < 3 || fd == a || fd == b || fd == dirfd(descriptors)) continue;
        if (posix_spawn_file_actions_addclose(&actions, (int)fd)) ok = false;
    }
    if (descriptors) closedir(descriptors);
#endif
    pid_t pid = -1;
    char* argv[] = { path, 0 };
    char* environment[] = { 0 };
    int error = ok ? posix_spawn(&pid, path, &actions, &attrs, argv, environment) : -1;
    posix_spawnattr_destroy(&attrs);
    posix_spawn_file_actions_destroy(&actions);
    close(b);
    if (error) { close(a); return false; }
    int flags = fcntl(a, F_GETFL, 0);
    if (flags < 0 || fcntl(a, F_SETFL, flags | O_NONBLOCK)) {
        close(a); kill(pid, SIGKILL); while (waitpid(pid, 0, 0) < 0 && errno == EINTR) {} return false;
    }
    m_fd = a; m_pid = (int)pid;
    return true;
}
bool cChildProcess::exchange(const cBuffer& request, cBuffer& reply, uint timeoutMs)
{
    if (m_fd < 0) return false;
    if (request.getSize() > MAX_FRAME) { stop(); return false; }
    long long now = milliseconds();
    if (now < 0 || !timeoutMs) { stop(); return false; }
    // Saturate the absolute deadline. Both frames share it so a slow
    // send cannot leave another full timeout for the response.
    long long deadline = ((uint64)timeoutMs > (uint64)(LLONG_MAX - now)) ? LLONG_MAX : now + (long long)timeoutMs;
    if (!sendFrame(m_fd, request, deadline) ||
        !readFrame(m_fd, reply, deadline)) { stop(); return false; }
    return true;
}
void cChildProcess::stop()
{
    if (m_fd >= 0) { close(m_fd); m_fd = -1; }
    if (m_pid > 0) {
                // Reap an already exited child before considering termination.
                // A running worker may be blocked on its next request.
        int status; pid_t r;
        do { r = waitpid((pid_t)m_pid, &status, WNOHANG); } while (r < 0 && errno == EINTR);
        if (r == 0) { kill((pid_t)m_pid, SIGKILL); while (waitpid((pid_t)m_pid, &status, 0) < 0 && errno == EINTR) {} }
        m_pid = -1;
    }
}
bool cChildProcess::receive(cBuffer& request) { return readFrame(STDIN_FILENO, request, -1); }
bool cChildProcess::respond(const cBuffer& reply) { return socketOptions(STDOUT_FILENO) && sendFrame(STDOUT_FILENO, reply, -1); }
