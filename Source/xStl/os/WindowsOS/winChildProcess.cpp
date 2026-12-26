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
 * @file winChildProcess.cpp
 * @brief Windows implementation of the cChildProcess message channel.
 *
 * @details Each direction uses a separate pipe. The parent issues
 *    overlapped operations against a shared exchange deadline. The
 *    worker receives synchronous standard input and output handles.
 *
 * @author Elad Raz
 */
#include "xStl/xStlPrecompiled.h"
#include "xStl/os/childProcess.h"
#include "xStl/os/sandboxProcess.h"
#include <windows.h>
#include <userenv.h>
#include <string.h>
#include <stdio.h>
#include <new>

#ifdef _MSC_VER
#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "advapi32.lib")
#endif

namespace {
const DWORD MAX_FRAME = 1024 * 1024;
/// Resources retained by the parent from successful launch until stop().
struct State {
    HANDLE input;       // parent writes to child stdin
    HANDLE output;      // parent reads child stdout
    HANDLE process;
    HANDLE job;
    wchar_t profile[64];
    State() : input(INVALID_HANDLE_VALUE), output(INVALID_HANDLE_VALUE), process(0), job(0) { profile[0] = 0; }
};

/**
 * @brief Hold the temporary AppContainer profile, job and launch attributes.
 *
 * The attribute list borrows these fields through CreateProcessW. A
 * successful launch transfers the job and profile to the parent's State.
 */
struct SandboxLaunch {
    wchar_t profile[64];
    PSID sid;
    HANDLE job;
    SECURITY_CAPABILITIES capabilities;
    DWORD childPolicy;
    DWORD64 mitigation;
    SandboxLaunch() : sid(0), job(0), childPolicy(PROCESS_CREATION_CHILD_PROCESS_RESTRICTED),
        mitigation(PROCESS_CREATION_MITIGATION_POLICY_PROHIBIT_DYNAMIC_CODE_ALWAYS_ON) {
        profile[0] = 0;
        memset(&capabilities, 0, sizeof(capabilities));
    }
    ~SandboxLaunch() {
        if (sid) FreeSid(sid);
        if (job) CloseHandle(job);
        if (profile[0]) DeleteAppContainerProfile(profile);
    }
    bool prepare(const cSandboxPolicy& policy) {
        if (policy.processLimit() != 1 || policy.memoryLimit() > (uint64)(SIZE_T)-1 ||
            (uint64)policy.cpuLimit() > (uint64)0x7fffffffffffffffULL / 10000) return false;
        // Each worker has a fresh private app data directory and registry.
        FILETIME time;
        GetSystemTimeAsFileTime(&time);
        static volatile LONG sequence = 0;
        wchar_t name[64];
        if (swprintf(name, 64, L"xStl.%08lx.%08lx%08lx.%08lx", GetCurrentProcessId(),
                     time.dwHighDateTime, time.dwLowDateTime,
                     (DWORD)InterlockedIncrement(&sequence)) < 0) return false;
        HRESULT hr = CreateAppContainerProfile(name, name, L"xStl isolated computation", 0, 0, &sid);
        if (FAILED(hr) || !sid) return false;
        lstrcpyW(profile, name);
        capabilities.AppContainerSid = sid;
        // No capabilities are granted, including network capabilities.
        job = CreateJobObjectW(0, 0);
        if (!job) return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
        memset(&limits, 0, sizeof(limits));
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
            JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
        limits.BasicLimitInformation.ActiveProcessLimit = 1;
        if (policy.memoryLimit()) {
            limits.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_PROCESS_MEMORY;
            limits.ProcessMemoryLimit = (SIZE_T)policy.memoryLimit();
        }
        if (policy.cpuLimit()) {
            limits.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_TIME;
            limits.BasicLimitInformation.PerJobUserTimeLimit.QuadPart = (LONGLONG)policy.cpuLimit() * 10000;
        }
        return SetInformationJobObject(job, JobObjectExtendedLimitInformation,
                                       &limits, sizeof(limits)) != FALSE;
    }
};

// Keep the name a single path component that can be passed to
// CreateProcessW as a sibling of the current executable.
bool validName(const cString& name, char* output, DWORD capacity)
{
    uint n = name.length();
    if (!n || n > 255 || n + 1 > capacity) return false;
    const character* s = name.getBuffer();
    for (uint i = 0; i < n; ++i) {
        unsigned long c = (unsigned long)s[i];
        if (c < 33 || c > 126 || c == '/' || c == '\\' || c == ':' || c == '"') return false;
        output[i] = (char)c;
    }
    output[n] = 0;
    return strcmp(output, ".") && strcmp(output, "..");
}

bool siblingPath(const cString& name, wchar_t* path, DWORD capacity)
{
    char leaf[260];
    if (!validName(name, leaf, sizeof(leaf))) return false;
    wchar_t module[MAX_PATH + 1];
    DWORD n = GetModuleFileNameW(0, module, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    wchar_t* slash = wcsrchr(module, L'\\');
    wchar_t* fslash = wcsrchr(module, L'/');
    if (fslash && (!slash || fslash > slash)) slash = fslash;
    if (!slash) return false;
    slash[1] = 0;
    wchar_t wideLeaf[260];
    for (uint i = 0; leaf[i]; ++i) wideLeaf[i] = (wchar_t)(unsigned char)leaf[i];
    wideLeaf[strlen(leaf)] = 0;
    size_t dirLen = wcslen(module), leafLen = wcslen(wideLeaf);
    bool hasExe = leafLen >= 4 && _wcsicmp(wideLeaf + leafLen - 4, L".exe") == 0;
    if (dirLen + leafLen + (hasExe ? 1 : 5) > capacity) return false;
    wcscpy(path, module); wcscat(path, wideLeaf);
    if (!hasExe) wcscat(path, L".exe");
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

DWORD remaining(ULONGLONG deadline)
{
    ULONGLONG now = GetTickCount64();
    if (now >= deadline) return 0;
    ULONGLONG left = deadline - now;
    return left > 0xfffffffeULL ? 0xfffffffeUL : (DWORD)left;
}

// The worker uses the infinite sentinel for synchronous transfers.
// On the parent side, wait for a cancelled operation to complete before
// releasing its stack-allocated OVERLAPPED structure and event.
bool transfer(HANDLE pipe, void* buffer, DWORD size, bool writing, ULONGLONG deadline)
{
    BYTE* p = (BYTE*)buffer;
    while (size) {
        DWORD chunk = size > 65536 ? 65536 : size;
        if (deadline == ~0ULL) {
            DWORD done = 0;
            BOOL ok = writing ? WriteFile(pipe, p, chunk, &done, 0)
                              : ReadFile(pipe, p, chunk, &done, 0);
            if (!ok || !done) return false;
            p += done; size -= done;
            continue;
        }
        if (!remaining(deadline)) return false;
        OVERLAPPED ov;
        memset(&ov, 0, sizeof(ov));
        ov.hEvent = CreateEventA(0, TRUE, FALSE, 0);
        if (!ov.hEvent) return false;
        DWORD done = 0;
        BOOL ok = writing ? WriteFile(pipe, p, chunk, &done, &ov)
                          : ReadFile(pipe, p, chunk, &done, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            DWORD wait = WaitForSingleObject(ov.hEvent, remaining(deadline));
            if (wait == WAIT_OBJECT_0) ok = GetOverlappedResult(pipe, &ov, &done, FALSE);
            else {
                CancelIo(pipe);
                WaitForSingleObject(ov.hEvent, INFINITE);
                GetOverlappedResult(pipe, &ov, &done, FALSE);
                ok = FALSE;
            }
        }
        CloseHandle(ov.hEvent);
        if (!ok || !done) return false;
        p += done; size -= done;
    }
    return true;
}

bool sendFrame(HANDLE pipe, const cBuffer& data, ULONGLONG deadline)
{
    uint n = data.getSize();
    if (n > MAX_FRAME) return false;
    BYTE header[4] = { (BYTE)(n >> 24), (BYTE)(n >> 16), (BYTE)(n >> 8), (BYTE)n };
    return transfer(pipe, header, 4, true, deadline) &&
           (!n || transfer(pipe, data.getBuffer(), n, true, deadline));
}

// Validate the length before allocation. Only a fully read frame
// replaces the buffer supplied by the caller.
bool readFrame(HANDLE pipe, cBuffer& data, ULONGLONG deadline)
{
    BYTE header[4];
    if (!transfer(pipe, header, 4, false, deadline)) return false;
    DWORD n = ((DWORD)header[0] << 24) | ((DWORD)header[1] << 16) |
              ((DWORD)header[2] << 8) | header[3];
    if (n > MAX_FRAME) return false;
    cBuffer temp(n);
    if (n && !transfer(pipe, temp.getBuffer(), n, false, deadline)) return false;
    data = temp;
    return true;
}

// A client may have opened its end before ConnectNamedPipe runs.
// Treat that race as a successful connection.
bool finishConnect(HANDLE pipe)
{
    OVERLAPPED ov;
    memset(&ov, 0, sizeof(ov));
    ov.hEvent = CreateEventA(0, TRUE, FALSE, 0);
    if (!ov.hEvent) return false;
    BOOL ok = ConnectNamedPipe(pipe, &ov);
    DWORD ignored = 0;
    if (!ok && GetLastError() == ERROR_PIPE_CONNECTED) ok = TRUE;
    else if (!ok && GetLastError() == ERROR_IO_PENDING) {
        DWORD wait = WaitForSingleObject(ov.hEvent, 10000);
        if (wait == WAIT_OBJECT_0) ok = GetOverlappedResult(pipe, &ov, &ignored, FALSE);
        else {
            CancelIo(pipe);
            WaitForSingleObject(ov.hEvent, INFINITE);
            GetOverlappedResult(pipe, &ov, &ignored, FALSE);
            ok = FALSE;
        }
    }
    CloseHandle(ov.hEvent);
    return ok != FALSE;
}

// A null policy preserves the ordinary child-process launch.
// For a restricted launch, set up the job and AppContainer before
// resuming the primary thread. Transfer ownership only after launch
// completes so the temporary SandboxLaunch cleans up every failure.
State* launchChild(const cString& siblingName, const cSandboxPolicy* policy)
{
    SandboxLaunch sandbox;
    if (policy && !sandbox.prepare(*policy)) return 0;
    wchar_t path[MAX_PATH + 300];
    if (!siblingPath(siblingName, path, sizeof(path) / sizeof(path[0]))) return 0;

    char inName[128], outName[128];
    DWORD pid = GetCurrentProcessId();
    static volatile LONG serial = 0;
    LONG id = InterlockedIncrement(&serial);
    sprintf(inName, "\\\\.\\pipe\\xstl-child-%lu-%ld-in", (unsigned long)pid, (long)id);
    sprintf(outName, "\\\\.\\pipe\\xstl-child-%lu-%ld-out", (unsigned long)pid, (long)id);
    HANDLE inServer = CreateNamedPipeA(inName, PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 65536, 0, 0);
    HANDLE outServer = CreateNamedPipeA(outName, PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 65536, 0, 0);
    if (inServer == INVALID_HANDLE_VALUE || outServer == INVALID_HANDLE_VALUE) {
        if (inServer != INVALID_HANDLE_VALUE) CloseHandle(inServer);
        if (outServer != INVALID_HANDLE_VALUE) CloseHandle(outServer);
        return 0;
    }
    HANDLE childIn = CreateFileA(inName, GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0);
    HANDLE childOut = CreateFileA(outName, GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (childIn == INVALID_HANDLE_VALUE || childOut == INVALID_HANDLE_VALUE) {
        if (childIn != INVALID_HANDLE_VALUE) CloseHandle(childIn);
        if (childOut != INVALID_HANDLE_VALUE) CloseHandle(childOut);
        CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    STARTUPINFOEXW sx;
    PROCESS_INFORMATION pi;
    memset(&sx, 0, sizeof(sx)); memset(&pi, 0, sizeof(pi));
    sx.StartupInfo.cb = sizeof(sx); sx.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    HANDLE nullError = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (nullError == INVALID_HANDLE_VALUE) {
        CloseHandle(childIn); CloseHandle(childOut); CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    sx.StartupInfo.hStdInput = childIn; sx.StartupInfo.hStdOutput = childOut;
    sx.StartupInfo.hStdError = nullError;
    if (!SetHandleInformation(childIn, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT) ||
        !SetHandleInformation(childOut, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT) ||
        !SetHandleInformation(nullError, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)) {
        CloseHandle(nullError); CloseHandle(childIn); CloseHandle(childOut);
        CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    SIZE_T attrBytes = 0;
    InitializeProcThreadAttributeList(0, policy ? 4 : 1, 0, &attrBytes);
    sx.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), 0, attrBytes);
    HANDLE inherited[3] = { childIn, childOut, nullError };
    bool initialized = sx.lpAttributeList &&
        InitializeProcThreadAttributeList(sx.lpAttributeList, policy ? 4 : 1, 0, &attrBytes);
    bool attrsOk = initialized && UpdateProcThreadAttribute(sx.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                  inherited, sizeof(inherited), 0, 0);
    if (attrsOk && policy) {
        attrsOk = UpdateProcThreadAttribute(sx.lpAttributeList, 0,
                    PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,
                    &sandbox.capabilities, sizeof(sandbox.capabilities), 0, 0) &&
                  UpdateProcThreadAttribute(sx.lpAttributeList, 0,
                    PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY,
                    &sandbox.childPolicy, sizeof(sandbox.childPolicy), 0, 0) &&
                  UpdateProcThreadAttribute(sx.lpAttributeList, 0,
                    PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY,
                    &sandbox.mitigation, sizeof(sandbox.mitigation), 0, 0);
    }
    if (!attrsOk) {
        if (initialized) DeleteProcThreadAttributeList(sx.lpAttributeList);
        if (sx.lpAttributeList) HeapFree(GetProcessHeap(), 0, sx.lpAttributeList);
        CloseHandle(nullError); CloseHandle(childIn); CloseHandle(childOut);
        CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    wchar_t command[MAX_PATH + 320];
    if (wcslen(path) + 3 > sizeof(command) / sizeof(command[0])) {
        DeleteProcThreadAttributeList(sx.lpAttributeList); HeapFree(GetProcessHeap(), 0, sx.lpAttributeList);
        CloseHandle(nullError); CloseHandle(childIn); CloseHandle(childOut); CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    command[0] = L'"'; wcscpy(command + 1, path); wcscat(command, L"\"");
    wchar_t root[MAX_PATH + 1]; DWORD rootLen = GetEnvironmentVariableW(L"SystemRoot", root, MAX_PATH);
    wchar_t env[MAX_PATH * 3 + 64];
    BOOL created = FALSE;
    if (rootLen && rootLen < MAX_PATH) {
        wchar_t* e = env;
        wcscpy(e, L"SystemRoot="); e += wcslen(e); wcscpy(e, root); e += wcslen(e); *e++ = 0;
        wcscpy(e, L"PATH="); e += wcslen(e); wcscpy(e, root); e += wcslen(e);
        wcscat(e, L"\\System32;"); e += wcslen(e); wcscpy(e, root); e += wcslen(e);
        wcscat(e, L"\\"); e += wcslen(e); *e++ = 0; *e = 0;
        created = CreateProcessW(path, command, 0, 0, TRUE,
            CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT |
                (policy ? CREATE_SUSPENDED : 0),
            env, 0, &sx.StartupInfo, &pi);
    }
    DeleteProcThreadAttributeList(sx.lpAttributeList); HeapFree(GetProcessHeap(), 0, sx.lpAttributeList);
    CloseHandle(nullError); CloseHandle(childIn); CloseHandle(childOut);
    if (!created) { CloseHandle(inServer); CloseHandle(outServer); return 0; }
    if (policy && !AssignProcessToJobObject(sandbox.job, pi.hProcess)) {
        TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    // Finish the pending server side of each client connection.
    if (!finishConnect(inServer) || !finishConnect(outServer)) {
        TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    State* state = new (std::nothrow) State;
    if (!state) { TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(inServer); CloseHandle(outServer); return 0; }
    if (policy && ResumeThread(pi.hThread) != 1) {
        delete state; TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(inServer); CloseHandle(outServer); return 0;
    }
    CloseHandle(pi.hThread);
    state->input = inServer; state->output = outServer; state->process = pi.hProcess;
    if (policy) {
        state->job = sandbox.job;
        sandbox.job = 0;
        lstrcpyW(state->profile, sandbox.profile);
        sandbox.profile[0] = 0;
    }
    return state;
}
}

cChildProcess::cChildProcess() : m_state(0) {}
cChildProcess::~cChildProcess() { stop(); }
bool cChildProcess::start(const cString& siblingName)
{
    stop(); m_state = launchChild(siblingName, 0); return m_state != 0;
}
bool cChildProcess::startRestricted(const cString& siblingName, const cSandboxPolicy& policy)
{
    stop(); m_state = launchChild(siblingName, &policy); return m_state != 0;
}

bool cChildProcess::exchange(const cBuffer& request, cBuffer& reply, uint timeoutMs)
{
    State* s = (State*)m_state;
    if (!s || !timeoutMs || request.getSize() > MAX_FRAME) { stop(); return false; }
    ULONGLONG now = GetTickCount64();
    ULONGLONG deadline = ((ULONGLONG)timeoutMs >= (~0ULL - now))
        ? ~1ULL : now + (ULONGLONG)timeoutMs;
    if (!sendFrame(s->input, request, deadline) || !readFrame(s->output, reply, deadline)) {
        stop(); return false;
    }
    return true;
}

void cChildProcess::stop()
{
    State* s = (State*)m_state;
    if (!s) return;
    m_state = 0;
    if (s->input != INVALID_HANDLE_VALUE) CloseHandle(s->input);
    if (s->output != INVALID_HANDLE_VALUE) CloseHandle(s->output);
    if (s->process) {
        if (WaitForSingleObject(s->process, 0) == WAIT_TIMEOUT) {
            TerminateProcess(s->process, 1);
            WaitForSingleObject(s->process, INFINITE);
        }
        CloseHandle(s->process);
    }
    if (s->job) CloseHandle(s->job);
    if (s->profile[0]) DeleteAppContainerProfile(s->profile);
    delete s;
}

bool cChildProcess::receive(cBuffer& request) { return readFrame(GetStdHandle(STD_INPUT_HANDLE), request, ~0ULL); }
bool cChildProcess::respond(const cBuffer& reply) { return sendFrame(GetStdHandle(STD_OUTPUT_HANDLE), reply, ~0ULL); }

// Verify the restrictions set by the parent before accepting any requests.
bool xstlEnterSandbox(const cSandboxPolicy& policy)
{
    if (policy.processLimit() != 1 || policy.memoryLimit() > (uint64)(SIZE_T)-1 ||
        (uint64)policy.cpuLimit() > (uint64)0x7fffffffffffffffULL / 10000) return false;
    HANDLE token = 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    DWORD contained = 0, size = 0;
    bool ok = GetTokenInformation(token, TokenIsAppContainer, &contained,
                                  sizeof(contained), &size) && contained;
    // The token must not carry any capability SIDs.
    union { DWORD_PTR alignment; unsigned char bytes[512]; } buffer;
    if (ok) {
        ok = GetTokenInformation(token, TokenCapabilities, buffer.bytes, sizeof(buffer.bytes), &size) &&
             ((TOKEN_GROUPS*)buffer.bytes)->GroupCount == 0;
    }
    CloseHandle(token);
    BOOL inJob = FALSE;
    if (!ok || !IsProcessInJob(GetCurrentProcess(), 0, &inJob) || !inJob) return false;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info;
    memset(&info, 0, sizeof(info));
    if (!QueryInformationJobObject(0, JobObjectExtendedLimitInformation, &info, sizeof(info), 0)) return false;
    DWORD required = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
    if ((info.BasicLimitInformation.LimitFlags & required) != required ||
        info.BasicLimitInformation.ActiveProcessLimit != 1) return false;
    if (policy.memoryLimit() &&
        (!(info.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_PROCESS_MEMORY) ||
         info.ProcessMemoryLimit > (SIZE_T)policy.memoryLimit())) return false;
    if (policy.cpuLimit() &&
        (!(info.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_JOB_TIME) ||
         info.BasicLimitInformation.PerJobUserTimeLimit.QuadPart > (LONGLONG)policy.cpuLimit() * 10000)) return false;
    PROCESS_MITIGATION_CHILD_PROCESS_POLICY child;
    PROCESS_MITIGATION_DYNAMIC_CODE_POLICY dynamic;
    memset(&child, 0, sizeof(child)); memset(&dynamic, 0, sizeof(dynamic));
    return GetProcessMitigationPolicy(GetCurrentProcess(), ProcessChildProcessPolicy, &child, sizeof(child)) &&
           child.NoChildProcessCreation && !child.AllowSecureProcessCreation &&
           GetProcessMitigationPolicy(GetCurrentProcess(), ProcessDynamicCodePolicy, &dynamic, sizeof(dynamic)) &&
           dynamic.ProhibitDynamicCode && !dynamic.AllowThreadOptOut && !dynamic.AllowRemoteDowngrade;
}
