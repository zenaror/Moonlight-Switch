// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise common-c's Switch join rule with the host thread API. The client
// only queues UI work. It must never tear down the connection in this callback.
#include "Limelight-internal.h"
#define __SWITCH__
#include "Connection.c"
#undef __SWITCH__
#undef NDEBUG
#include <assert.h>
#include <errno.h>
#include <pthread.h>

static atomic_int attempts, joins, notices, noticeCode;
static int creationError;
static bool interruptDuringCreate;
static pthread_barrier_t together;

int PltCreateThread(const char* name, ThreadEntry fn, void* ctx, PLT_THREAD* thread) {
    assert(strcmp(name, "AsyncTerm") == 0 && thread == &terminationCallbackThread);
    assert(atomic_fetch_add(&attempts, 1) == 0);
    if (interruptDuringCreate) LiInterruptConnection();
    if (creationError) return creationError;
    fn(ctx);
    return 0;
}

void PltJoinThread(PLT_THREAD* thread) {
    assert(!creationError && thread == &terminationCallbackThread);
    assert(atomic_fetch_add(&joins, 1) == 0);
}

static void enqueueNotice(int code) {
    assert(atomic_fetch_add(&notices, 1) == 0);
    noticeCode = code;
}

static void setup(int error) {
    originalTerminationCallback = enqueueNotice;
    alreadyTerminated = false;
    ConnectionInterrupted = false;
    attempts = joins = notices = noticeCode = 0;
    creationError = error;
    interruptDuringCreate = false;
}

static void* fail(void* ptr) {
    pthread_barrier_wait(&together);
    ClInternalConnectionTerminated(*(const int*)ptr);
    return NULL;
}

int main(void) {
    const int failures[] = {0, EAGAIN, -1};
    for (unsigned i = 0; i < sizeof(failures) / sizeof(failures[0]); ++i) {
        int err = failures[i];
        setup(err);
        ClInternalConnectionTerminated(ML_ERROR_NO_VIDEO_FRAME);
        ClInternalConnectionTerminated(0);
        assert(notices == 1 && noticeCode == ML_ERROR_NO_VIDEO_FRAME);
        assert(attempts == 1 && joins == (err == 0));

        setup(err);
        ClInternalConnectionTerminated(0);
        ClInternalConnectionTerminated(EIO);
        assert(notices == 1 && noticeCode == 0);

        setup(err);
        LiInterruptConnection();
        ClInternalConnectionTerminated(EIO);
        assert(!attempts && !notices && !joins);

        if (err) {
            setup(err);
            interruptDuringCreate = true;
            ClInternalConnectionTerminated(EIO);
            assert(attempts == 1 && !joins && !notices);
        }

        setup(err);
        pthread_t a, b;
        int audio = EIO, video = ML_ERROR_NO_VIDEO_FRAME;
        assert(!pthread_barrier_init(&together, NULL, 2));
        assert(!pthread_create(&a, NULL, fail, &audio));
        assert(!pthread_create(&b, NULL, fail, &video));
        assert(!pthread_join(a, NULL));
        assert(!pthread_join(b, NULL));
        assert(!pthread_barrier_destroy(&together));
        assert(notices == 1 && (noticeCode == audio || noticeCode == video));
        assert(attempts == 1 && joins == (err == 0));
    }
    return 0;
}
