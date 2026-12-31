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

/*
 * test_posixSignals.cpp
 *
 * Tests cPosixSignals (Unix: Linux and macOS): the catchers set bits in the
 * word of the receiving thread, coalescing, the siginfo record, per-thread
 * masks and pending sets, EINTR and SA_RESTART on a blocked read, the
 * registration checks, and the ignore and default dispositions. Only SIGUSR1
 * and SIGUSR2 are used on every platform; the real-time signal, the tgkill
 * sender and the /proc checks are Linux only.
 *
 * Author: Elad Raz <e@eladraz.com>
 */

// System headers come before xStl/types.h, which defines the 'uint' macro. The
// POSIX headers do not exist on Windows (_WIN32 is defined before any header).
#if !defined(_WIN32)
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#endif

#include "xStl/types.h"
#include "xStl/os/thread.h"
#include "xStl/os/posixProcess.h"
#include "tests.h"

#if defined(XSTL_LINUX)

#include "xStl/os/unixOS/posixSignals.h"

namespace {

#define TEST_SIG_A SIGUSR1
#define TEST_SIG_B SIGUSR2
#define TEST_BIT(sig) ((uint64)1 << ((sig) - 1))

#if defined(__linux__)
#define TEST_SIG_RT (SIGRTMIN + 2)
// A tid no thread of this process has (Linux pid_max is at most 2^22).
#define TEST_BAD_TID 0x7ffffff0
#endif

// A thread of this process as the signal senders address it.
struct sTarget
{
    uint64 tid;         ///< The id from cThread::getCurrentId().
    pthread_t handle;   ///< The pthread handle, for pthread_kill.
};

sTarget currentTarget()
{
    sTarget target;
    target.tid = cThread::getCurrentId();
    target.handle = pthread_self();
    return target;
}

// Sends a signal to a thread of this process. Returns 0 or -errno.
int32 signalTarget(const sTarget& target, int32 signo)
{
#if defined(__linux__)
    (void)target.handle;
    return cPosixSignals::sendToThread((int32)target.tid, signo);
#else
    int rc = pthread_kill(target.handle, signo);
    return (rc == 0) ? 0 : -rc;
#endif
}

void sleepMs(long ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

// Waits up to about 10 s until a flag is set. Returns true when it is.
bool waitFlag(volatile uint32* flag)
{
    for (int i = 0; i < 10000; i++)
    {
        if (__atomic_load_n(flag, __ATOMIC_ACQUIRE) != 0)
        {
            return true;
        }
        sleepMs(1);
    }
    return false;
}

// Waits up to about 10 s until all the bits are set in the word.
bool waitBits(volatile uint64* word, uint64 bits)
{
    for (int i = 0; i < 10000; i++)
    {
        if ((__atomic_load_n(word, __ATOMIC_ACQUIRE) & bits) == bits)
        {
            return true;
        }
        sleepMs(1);
    }
    return false;
}

#if defined(__linux__)
// The state letter of a thread of this process, from /proc, or 0.
char threadState(uint64 tid)
{
    char path[96];
    snprintf(path, sizeof(path), "/proc/self/task/%d/stat", (int)tid);
    int fd = open(path, O_RDONLY);
    if (fd < 0)
    {
        return 0;
    }
    char buf[512];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
    {
        return 0;
    }
    buf[n] = 0;
    // The format is "tid (comm) S ...": the state follows ") ".
    char* p = strrchr(buf, ')');
    if (p == NULL || p[1] == 0 || p[2] == 0)
    {
        return 0;
    }
    return p[2];
}
#endif

// Waits until the thread has been told to read and is asleep in the read.
// Linux checks the thread state; elsewhere a short sleep gives it time.
bool waitBlockedInRead(volatile uint32* inRead, const sTarget& target)
{
    for (int i = 0; i < 10000; i++)
    {
        if (__atomic_load_n(inRead, __ATOMIC_ACQUIRE) != 0)
        {
#if defined(__linux__)
            if (threadState(target.tid) == 'S')
            {
                return true;
            }
#else
            (void)target;
            sleepMs(50);
            return true;
#endif
        }
        sleepMs(1);
    }
    return false;
}

// Installs a catcher and fails the test when it does not succeed.
void installOk(int32 signo, uint32 flags)
{
    TESTS_ASSERT(cPosixSignals::installCatcher(signo, flags) == 0);
}

// Restores the calling thread's mask when it goes out of scope.
struct sMaskGuard
{
    uint64 saved;
    sMaskGuard()
    {
        TESTS_ASSERT(cPosixSignals::getMask(&saved) == 0);
    }
    ~sMaskGuard()
    {
        cPosixSignals::setMask(cPosixSignals::MASK_SETMASK, saved);
    }
};

// Unregisters the calling thread's word when it goes out of scope.
struct sRegisterGuard
{
    ~sRegisterGuard()
    {
        cPosixSignals::registerPendingWord(NULL);
    }
};

// Pending word, identity and state of a thread that waits for a signal.
struct sRouteRecord
{
    volatile uint64 pending;
    volatile uint32 ready;
    volatile uint32 stop;
    sTarget target;
};

// Sets its record and exits at once, without waiting for a stop.
void* exitRoutine(void* arg)
{
    sRouteRecord* record = static_cast<sRouteRecord*>(arg);
    record->target = currentTarget();
    __atomic_store_n(&record->ready, 1u, __ATOMIC_RELEASE);
    return NULL;
}

void* routeRoutine(void* arg)
{
    sRouteRecord* record = static_cast<sRouteRecord*>(arg);
    TESTS_ASSERT(cPosixSignals::registerPendingWord(&record->pending) == 0);
    record->target = currentTarget();
    __atomic_store_n(&record->ready, 1u, __ATOMIC_RELEASE);
    while (__atomic_load_n(&record->stop, __ATOMIC_ACQUIRE) == 0)
    {
        sleepMs(1);
    }
    cPosixSignals::registerPendingWord(NULL);
    return NULL;
}

// A thread that reads one byte from a pipe, with its own pending word.
struct sReadRecord
{
    volatile uint64 pending;
    volatile uint32 inRead;
    volatile uint32 done;
    sTarget target;
    int fd;
    ssize_t result;
    int savedErrno;
    char byte;
};

void* readRoutine(void* arg)
{
    sReadRecord* record = static_cast<sReadRecord*>(arg);
    TESTS_ASSERT(cPosixSignals::registerPendingWord(&record->pending) == 0);
    record->target = currentTarget();
    __atomic_store_n(&record->inRead, 1u, __ATOMIC_RELEASE);
    char c = 0;
    ssize_t n = read(record->fd, &c, 1);
    record->savedErrno = errno;
    record->result = n;
    record->byte = c;
    __atomic_store_n(&record->done, 1u, __ATOMIC_RELEASE);
    cPosixSignals::registerPendingWord(NULL);
    return NULL;
}

// Starts a thread and waits until its routine has set its record.
void startAndWait(cThread& thread, ThreadRoutine routine, void* arg,
                  volatile uint32* ready)
{
    TESTS_ASSERT(thread.tryExecute(routine, arg) == 0);
    TESTS_ASSERT(waitFlag(ready));
}

class cTestPosixSignals : public cTestObject {
public:
    // Two threads each have their own word. A signal to one sets only its bit.
    void test_wordOfReceivingThread()
    {
        sRouteRecord a;
        sRouteRecord b;
        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        cThread threadA;
        cThread threadB;
        startAndWait(threadA, routeRoutine, &a, &a.ready);
        startAndWait(threadB, routeRoutine, &b, &b.ready);
        TESTS_ASSERT(a.target.tid != b.target.tid);

        installOk(TEST_SIG_A, 0);
        TESTS_ASSERT(signalTarget(a.target, TEST_SIG_A) == 0);
        TESTS_ASSERT(waitBits(&a.pending, TEST_BIT(TEST_SIG_A)));
        sleepMs(20);
        TESTS_ASSERT(a.pending == TEST_BIT(TEST_SIG_A));
        TESTS_ASSERT(b.pending == 0);

        TESTS_ASSERT(signalTarget(b.target, TEST_SIG_A) == 0);
        TESTS_ASSERT(waitBits(&b.pending, TEST_BIT(TEST_SIG_A)));
        sleepMs(20);
        TESTS_ASSERT(a.pending == TEST_BIT(TEST_SIG_A));
        TESTS_ASSERT(b.pending == TEST_BIT(TEST_SIG_A));

        __atomic_store_n(&a.stop, 1u, __ATOMIC_RELEASE);
        __atomic_store_n(&b.stop, 1u, __ATOMIC_RELEASE);
        threadA.wait();
        threadB.wait();
    }

    // Two quick sends to a blocked standard signal give one pending bit and one
    // run. On Linux, two sends of a blocked real-time signal are queued by the
    // kernel, so the handler runs twice, but the word still gets one bit.
    void test_coalescing()
    {
        sMaskGuard maskGuard;
        sRegisterGuard registerGuard;
        volatile uint64 pending = 0;
        TESTS_ASSERT(cPosixSignals::registerPendingWord(&pending) == 0);
        installOk(TEST_SIG_A, 0);

        sTarget self = currentTarget();
        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_BLOCK,
                                            TEST_BIT(TEST_SIG_A)) == 0);
        cPosixSignals::sDelivery before;
        cPosixSignals::lastDelivery(&before);

        TESTS_ASSERT(signalTarget(self, TEST_SIG_A) == 0);
        TESTS_ASSERT(signalTarget(self, TEST_SIG_A) == 0);
        uint64 pendingNow = 0;
        TESTS_ASSERT(cPosixSignals::getPending(&pendingNow) == 0);
        TESTS_ASSERT((pendingNow & TEST_BIT(TEST_SIG_A)) != 0);
        TESTS_ASSERT(pending == 0);
        cPosixSignals::sDelivery during;
        cPosixSignals::lastDelivery(&during);
        TESTS_ASSERT(during.count == before.count);

        // Unblocking delivers the pending signal before setMask returns.
        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_UNBLOCK,
                                            TEST_BIT(TEST_SIG_A)) == 0);
        cPosixSignals::sDelivery after;
        cPosixSignals::lastDelivery(&after);
        TESTS_ASSERT(after.count == before.count + 1);
        TESTS_ASSERT(after.signo == TEST_SIG_A);
        TESTS_ASSERT(pending == TEST_BIT(TEST_SIG_A));
        TESTS_ASSERT(cPosixSignals::getPending(&pendingNow) == 0);
        TESTS_ASSERT((pendingNow & TEST_BIT(TEST_SIG_A)) == 0);

#if defined(__linux__)
        // Real-time: two queued instances, two runs, one bit.
        installOk(TEST_SIG_RT, 0);
        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_BLOCK,
                                            TEST_BIT(TEST_SIG_RT)) == 0);
        pending = 0;
        TESTS_ASSERT(cPosixSignals::sendToThread((int32)self.tid, TEST_SIG_RT) == 0);
        TESTS_ASSERT(cPosixSignals::sendToThread((int32)self.tid, TEST_SIG_RT) == 0);
        cPosixSignals::lastDelivery(&before);
        TESTS_ASSERT(pending == 0);
        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_UNBLOCK,
                                            TEST_BIT(TEST_SIG_RT)) == 0);
        cPosixSignals::lastDelivery(&after);
        TESTS_ASSERT(after.count == before.count + 2);
        TESTS_ASSERT(after.signo == TEST_SIG_RT);
        TESTS_ASSERT(pending == TEST_BIT(TEST_SIG_RT));
#endif
    }

    // The record of the last delivery holds the sender's pid and uid. On Linux
    // a tgkill sender also gives si_code SI_TKILL.
    void test_siginfoRecord()
    {
        sRegisterGuard registerGuard;
        volatile uint64 pending = 0;
        TESTS_ASSERT(cPosixSignals::registerPendingWord(&pending) == 0);
        installOk(TEST_SIG_A, 0);

        TESTS_ASSERT(signalTarget(currentTarget(), TEST_SIG_A) == 0);
        TESTS_ASSERT(waitBits(&pending, TEST_BIT(TEST_SIG_A)));
        cPosixSignals::sDelivery record;
        cPosixSignals::lastDelivery(&record);
        TESTS_ASSERT(record.signo == TEST_SIG_A);
        TESTS_ASSERT(record.pid == (int32)getpid());
        TESTS_ASSERT(record.uid == (uint32)getuid());
#if defined(__linux__)
        TESTS_ASSERT(record.code == SI_TKILL);
#endif
    }

    // A blocked signal stays pending and is delivered on unblock. SETMASK and
    // the mask get round-trip exactly.
    void test_perThreadMask()
    {
        sMaskGuard maskGuard;
        sRegisterGuard registerGuard;
        volatile uint64 pending = 0;
        TESTS_ASSERT(cPosixSignals::registerPendingWord(&pending) == 0);
        installOk(TEST_SIG_B, 0);
        sTarget self = currentTarget();

        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_BLOCK,
                                            TEST_BIT(TEST_SIG_B)) == 0);
        uint64 mask = 0;
        TESTS_ASSERT(cPosixSignals::getMask(&mask) == 0);
        TESTS_ASSERT((mask & TEST_BIT(TEST_SIG_B)) != 0);

        cPosixSignals::sDelivery before;
        cPosixSignals::lastDelivery(&before);
        TESTS_ASSERT(signalTarget(self, TEST_SIG_B) == 0);
        uint64 pendingNow = 0;
        TESTS_ASSERT(cPosixSignals::getPending(&pendingNow) == 0);
        TESTS_ASSERT((pendingNow & TEST_BIT(TEST_SIG_B)) != 0);
        TESTS_ASSERT(pending == 0);

        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_UNBLOCK,
                                            TEST_BIT(TEST_SIG_B)) == 0);
        TESTS_ASSERT(pending == TEST_BIT(TEST_SIG_B));
        cPosixSignals::sDelivery after;
        cPosixSignals::lastDelivery(&after);
        TESTS_ASSERT(after.count == before.count + 1);
        TESTS_ASSERT(cPosixSignals::getPending(&pendingNow) == 0);
        TESTS_ASSERT((pendingNow & TEST_BIT(TEST_SIG_B)) == 0);

        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_SETMASK,
                                            TEST_BIT(TEST_SIG_B)) == 0);
        TESTS_ASSERT(cPosixSignals::getMask(&mask) == 0);
        TESTS_ASSERT(mask == TEST_BIT(TEST_SIG_B));
        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_SETMASK, 0) == 0);
        TESTS_ASSERT(cPosixSignals::getMask(&mask) == 0);
        TESTS_ASSERT(mask == 0);
        TESTS_ASSERT(cPosixSignals::setMask(99, 0) == -EINVAL);
    }

    // A blocked read is interrupted by a catcher without SA_RESTART: EINTR.
    void test_blockedReadEintr()
    {
        installOk(TEST_SIG_A, 0);
        int fds[2];
        TESTS_ASSERT(pipe(fds) == 0);
        sReadRecord record;
        memset(&record, 0, sizeof(record));
        record.fd = fds[0];
        cThread thread;
        startAndWait(thread, readRoutine, &record, &record.inRead);
        TESTS_ASSERT(waitBlockedInRead(&record.inRead, record.target));

        TESTS_ASSERT(signalTarget(record.target, TEST_SIG_A) == 0);
        thread.wait();
        TESTS_ASSERT(record.done == 1);
        TESTS_ASSERT(record.result == -1);
        TESTS_ASSERT(record.savedErrno == EINTR);
        TESTS_ASSERT(record.pending == TEST_BIT(TEST_SIG_A));
        close(fds[0]);
        close(fds[1]);
    }

    // With SA_RESTART the kernel restarts the read after the catcher ran, so
    // the read completes with the byte written after the signal.
    void test_blockedReadRestart()
    {
        installOk(TEST_SIG_A, cPosixSignals::FLAG_RESTART);
        int fds[2];
        TESTS_ASSERT(pipe(fds) == 0);
        sReadRecord record;
        memset(&record, 0, sizeof(record));
        record.fd = fds[0];
        cThread thread;
        startAndWait(thread, readRoutine, &record, &record.inRead);
        TESTS_ASSERT(waitBlockedInRead(&record.inRead, record.target));

        TESTS_ASSERT(signalTarget(record.target, TEST_SIG_A) == 0);
        TESTS_ASSERT(waitBits(&record.pending, TEST_BIT(TEST_SIG_A)));
        sleepMs(20);
        TESTS_ASSERT(record.done == 0);

        TESTS_ASSERT(write(fds[1], "x", 1) == 1);
        thread.wait();
        TESTS_ASSERT(record.result == 1);
        TESTS_ASSERT(record.byte == 'x');
        close(fds[0]);
        close(fds[1]);
    }

    // Bad arguments give the errno, and probing a thread with signal 0
    // succeeds.
    void test_errorResults()
    {
        TESTS_ASSERT(signalTarget(currentTarget(), 0) == 0);
        TESTS_ASSERT(cPosixSignals::installCatcher(0, 0) == -EINVAL);
        TESTS_ASSERT(cPosixSignals::installCatcher(cPosixSignals::MAX_SIGNAL + 1, 0)
                     == -EINVAL);
        // Synchronous faults belong to cFaultCatcher: the call is refused and
        // the disposition is left as it was.
        const int32 faults[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
        for (uint32 i = 0; i < sizeof(faults) / sizeof(faults[0]); i++)
        {
            struct sigaction before, after;
            TESTS_ASSERT(sigaction(faults[i], NULL, &before) == 0);
            TESTS_ASSERT(cPosixSignals::installCatcher(faults[i], 0) == -EINVAL);
            TESTS_ASSERT(sigaction(faults[i], NULL, &after) == 0);
            TESTS_ASSERT(after.sa_handler == before.sa_handler);
            TESTS_ASSERT(after.sa_flags == before.sa_flags);
        }
        TESTS_ASSERT(cPosixProcess::setDisposition(SIGKILL,
                                                   cPosixProcess::DISPOSITION_DEFAULT)
                     == -EINVAL);
        uint64 unused = 0;
        TESTS_ASSERT(cPosixSignals::setMask(cPosixSignals::MASK_BLOCK, 0) == 0);
        TESTS_ASSERT(cPosixSignals::getPending(&unused) == 0);
#if defined(__linux__)
        TESTS_ASSERT(cPosixSignals::sendToThread(TEST_BAD_TID, TEST_SIG_A) == -ESRCH);
        TESTS_ASSERT(cPosixSignals::sendToThread((int32)cThread::getCurrentId(), 65)
                     == -EINVAL);
#endif
    }

    // A registered misaligned word is refused, and NULL unregisters.
    void test_registerWordChecks()
    {
        sRegisterGuard registerGuard;
        volatile uint64 words[2] = { 0, 0 };
        volatile uint64* misaligned =
            (volatile uint64*)((volatile char*)&words[0] + 4);
        TESTS_ASSERT(cPosixSignals::registerPendingWord(misaligned) == -EINVAL);
        TESTS_ASSERT(cPosixSignals::registerPendingWord(&words[0]) == 0);
        TESTS_ASSERT(cPosixSignals::registerPendingWord(NULL) == 0);
    }

    // SIG_IGN discards the signal at once, and the default disposition is put
    // back with cPosixProcess. A catcher installed again works.
    void test_ignoreAndDefault()
    {
        sRegisterGuard registerGuard;
        volatile uint64 pending = 0;
        TESTS_ASSERT(cPosixSignals::registerPendingWord(&pending) == 0);
        installOk(TEST_SIG_B, 0);
        sTarget self = currentTarget();

        TESTS_ASSERT(cPosixProcess::setDisposition(TEST_SIG_B,
                                                   cPosixProcess::DISPOSITION_IGNORE)
                     == 0);
        struct sigaction current;
        TESTS_ASSERT(sigaction(TEST_SIG_B, NULL, &current) == 0);
        TESTS_ASSERT(current.sa_handler == SIG_IGN);
        cPosixSignals::sDelivery before;
        cPosixSignals::lastDelivery(&before);
        TESTS_ASSERT(signalTarget(self, TEST_SIG_B) == 0);
        uint64 pendingNow = 0;
        TESTS_ASSERT(cPosixSignals::getPending(&pendingNow) == 0);
        TESTS_ASSERT((pendingNow & TEST_BIT(TEST_SIG_B)) == 0);
        TESTS_ASSERT(pending == 0);
        cPosixSignals::sDelivery after;
        cPosixSignals::lastDelivery(&after);
        TESTS_ASSERT(after.count == before.count);

        TESTS_ASSERT(cPosixProcess::setDisposition(TEST_SIG_B,
                                                   cPosixProcess::DISPOSITION_DEFAULT)
                     == 0);
        TESTS_ASSERT(sigaction(TEST_SIG_B, NULL, &current) == 0);
        TESTS_ASSERT(current.sa_handler == SIG_DFL);

        installOk(TEST_SIG_B, 0);
        TESTS_ASSERT(signalTarget(self, TEST_SIG_B) == 0);
        TESTS_ASSERT(waitBits(&pending, TEST_BIT(TEST_SIG_B)));
    }

    // A handle of a thread that has exited but is not joined yet: the call
    // returns 0 or -ESRCH, as the header says the result is platform dependent.
    // The thread is joined afterwards, so the handle is not used after the join.
    void test_sendToExitedUnjoinedThread()
    {
        sRouteRecord a;
        memset(&a, 0, sizeof(a));
        cThread threadA;
        TESTS_ASSERT(threadA.tryExecute(exitRoutine, &a) == 0);
        TESTS_ASSERT(waitFlag(&a.ready));
        sleepMs(20);

        installOk(TEST_SIG_A, 0);
        const uint64 handle = (uint64)(uintptr_t)a.target.handle;
        const int32 rc = cPosixSignals::sendToThreadHandle(handle, TEST_SIG_A);
        TESTS_ASSERT(rc == 0 || rc == -ESRCH);
        threadA.wait();
    }

    // sendToThreadHandle reaches the thread its handle names: only that
    // thread's bit is set. Signal 0 checks that the thread is alive, and a
    // number the platform does not have is refused.
    void test_sendToThreadHandle()
    {
        sRouteRecord a;
        memset(&a, 0, sizeof(a));
        cThread threadA;
        startAndWait(threadA, routeRoutine, &a, &a.ready);

        sRegisterGuard registerGuard;
        volatile uint64 mainPending = 0;
        TESTS_ASSERT(cPosixSignals::registerPendingWord(&mainPending) == 0);
        installOk(TEST_SIG_A, 0);

        const uint64 handle = (uint64)(uintptr_t)a.target.handle;
        TESTS_ASSERT(cPosixSignals::sendToThreadHandle(handle, 0) == 0);
        TESTS_ASSERT(cPosixSignals::sendToThreadHandle(handle, 65) == -EINVAL);
        TESTS_ASSERT(cPosixSignals::sendToThreadHandle(handle, TEST_SIG_A) == 0);
        TESTS_ASSERT(waitBits(&a.pending, TEST_BIT(TEST_SIG_A)));
        sleepMs(20);
        TESTS_ASSERT(a.pending == TEST_BIT(TEST_SIG_A));
        TESTS_ASSERT(mainPending == 0);

        __atomic_store_n(&a.stop, 1u, __ATOMIC_RELEASE);
        threadA.wait();
    }

    virtual void test()
    {
        test_sendToThreadHandle();
        test_sendToExitedUnjoinedThread();
        test_wordOfReceivingThread();
        test_coalescing();
        test_siginfoRecord();
        test_perThreadMask();
        test_blockedReadEintr();
        test_blockedReadRestart();
        test_errorResults();
        test_registerWordChecks();
        test_ignoreAndDefault();
    }

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};

// Instance test object
cTestPosixSignals g_globalTestPosixSignals;

} // namespace

#else

class cTestPosixSignals : public cTestObject {
public:
    // No signal catchers on this platform; nothing to test
    virtual void test() {}
    virtual cString getName() { return __FILE__; }
};

cTestPosixSignals g_globalTestPosixSignals;

#endif
