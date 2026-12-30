// SPDX-License-Identifier: GPL-3.0-or-later
// Run the actual receive loop with scripted UDP reads and a monotonic clock.
#include "Limelight-internal.h"
// Run one iteration of the real ping loop per tick. Never open a socket.
static unsigned scriptedPings;
#define sendto(fd, buf, len, ...) ((void)(buf), (void)(len), (void)++scriptedPings)
#include "VideoStream.c"
#undef sendto
#include "FoundationFec.h"
#undef NDEBUG
#include <assert.h>

STREAM_CONFIGURATION StreamConfig;
CONNECTION_LISTENER_CALLBACKS ListenerCallbacks;
uint32_t EncryptionFeaturesEnabled;
struct sockaddr_storage RemoteAddr;
SOCKADDR_LEN AddrLen;
SS_PING VideoPingPayload;
uint16_t VideoPortNumber = 1;
static bool pingDone;
static unsigned polls, limit, progressEvery, jumpAt, errorAt, stopAt, rejectAt, probeCount;
static unsigned completed, partialUntil;
static uint64_t now, probedAt;
static bool interrupted, initialPacket, complete;
static int ended;

bool PltIsThreadInterrupted(PLT_THREAD* t) {
    if (t == &udpPingThread) return pingDone;
    assert(t == &receiveThread);
    return interrupted || polls >= limit;
}
void PltSleepMsInterruptible(PLT_THREAD* t, uint32_t duration) {
    assert(t == &udpPingThread && duration == 500);
    pingDone = true;
}
uint64_t PltGetMillis(void) { return now; }
uint32_t foundationLastCompleteFrame(void) { return completed; }
void LiRequestIdrFrame(void) {
    ++probeCount;
    probedAt = now;
}
static void terminate(int code) {
    assert(!ended && code != 0);
    ended = code;
}
int setNonFatalRecvTimeoutMs(SOCKET fd, int ms) {
    assert(ms == 100);
    return 0;
}
int recvUdpSocket(SOCKET fd, char* data, int size, bool selectMode,
                  struct sockaddr_storage* addr, SOCKADDR_LEN* len) {
    ++polls;
    now += polls == jumpAt ? 30000 : 100;
    if (polls % 5 == 0) {
        pingDone = false;
        VideoPingThreadProc(NULL);
    }
    if (polls == stopAt) interrupted = true;
    if (polls == errorAt) {
        errno = EIO;
        return -1;
    }
    if ((polls == 1 && initialPacket) || (progressEvery && polls % progressEvery == 0) ||
            polls == rejectAt) {
        memset(data, 0, size);
        return size;
    }
    return 0;
}
uint32_t RtpvGetCurrentFrameNumber(PRTP_VIDEO_QUEUE q) { return 1; }
int RtpvAddPacket(PRTP_VIDEO_QUEUE q, PRTP_PACKET data, int size, PRTPV_QUEUE_ENTRY entry) {
    if (polls == rejectAt) return RTPF_RET_REJECTED;
    // A queued packet does not imply delivery of a complete picture. Only
    // the first picture here is a keyframe. Subsequent frames still count.
    if (complete && (polls == 1 || polls > partialUntil)) {
        if (!completed) notifyKeyFrameReceived();
        ++completed;
    }
    free(data);
    return RTPF_RET_QUEUED;
}
static void setup(bool foundation, unsigned count) {
    StreamConfig.packetSize = 1024;
    ListenerCallbacks.connectionTerminated = terminate;
    foundationFecConfigure(foundation);
    atomic_store(&receivedDataFromPeer, false);
    atomic_store(&foundationProgressDue, false);
    receivedFullFrame = false;
    completed = partialUntil = scriptedPings = 0;
    firstDataTimeMs = 0;
    initialPacket = complete = true;
    interrupted = false;
    now = probedAt = 0;
    polls = probeCount = progressEvery = jumpAt = errorAt = stopAt = rejectAt = 0;
    ended = 0;
    limit = count;
}

int main(void) {
    setup(true, 350);
    VideoReceiveThreadProc(NULL);
    assert(ended == ML_ERROR_NO_VIDEO_FRAME && probeCount == 1);
    assert(probedAt == 5200 && now == 10200 && polls == 102);

    setup(true, 350);
    progressEvery = 5; // The host repeats a static image every 500 ms.
    VideoReceiveThreadProc(NULL);
    assert(!ended && !probeCount && polls == 350);

    setup(true, 350);
    progressEvery = 1; // Every poll has data, but only the first frame completes.
    partialUntil = 350;
    VideoReceiveThreadProc(NULL);
    assert(ended == ML_ERROR_NO_VIDEO_FRAME && completed == 1);
    assert(scriptedPings == 21 && probeCount == 1 && probedAt == 5500 && now == 10500);

    setup(true, 350);
    progressEvery = 1; // Progress resumes on the last read before expiry.
    partialUntil = 104;
    VideoReceiveThreadProc(NULL);
    assert(!ended && probeCount == 1 && completed == 247);

    setup(true, 350);
    progressEvery = 5; // Incomplete frames interleaved with empty reads.
    partialUntil = 350;
    VideoReceiveThreadProc(NULL);
    assert(ended == ML_ERROR_NO_VIDEO_FRAME && probeCount == 1 && polls == 102);

    setup(true, 350);
    progressEvery = 1;
    partialUntil = 350;
    stopAt = 105; // An intentional stop wins over a pending tick.
    VideoReceiveThreadProc(NULL);
    assert(!ended && probeCount == 1 && completed == 1);

    setup(true, 350);
    progressEvery = 1;
    partialUntil = 350;
    jumpAt = 60; // A long suspend after the first request gets a fresh interval.
    VideoReceiveThreadProc(NULL);
    assert(ended == ML_ERROR_NO_VIDEO_FRAME && completed == 1);
    assert(probeCount == 2 && probedAt == 40900 && now == 45900);

    setup(false, 350);
    progressEvery = 1;
    partialUntil = 350;
    VideoReceiveThreadProc(NULL);
    assert(!ended && !probeCount && polls == 350);

    setup(true, 195);
    progressEvery = 97; // Both stalls end after the request, before reconnect.
    VideoReceiveThreadProc(NULL);
    assert(!ended && probeCount == 2);

    setup(true, 350);
    rejectAt = 90; // A rejected packet cannot prove recovery.
    VideoReceiveThreadProc(NULL);
    assert(ended == ML_ERROR_NO_VIDEO_FRAME && polls == 102 && probeCount == 1);

    setup(true, 120);
    jumpAt = 50;
    VideoReceiveThreadProc(NULL);
    assert(!ended && probeCount == 1 && probedAt == 39900);

    setup(true, 350);
    stopAt = 102;
    VideoReceiveThreadProc(NULL);
    assert(!ended && probeCount == 1);

    setup(true, 350);
    initialPacket = false;
    VideoReceiveThreadProc(NULL);
    assert(ended == ML_ERROR_NO_VIDEO_TRAFFIC && polls == 100 && !probeCount);

    setup(true, 350);
    complete = false;
    progressEvery = 1;
    VideoReceiveThreadProc(NULL);
    assert(ended == ML_ERROR_NO_VIDEO_FRAME && polls == 101 && !probeCount);

    setup(true, 350);
    errorAt = 4;
    VideoReceiveThreadProc(NULL);
    assert(ended == EIO && polls == 4 && !probeCount);

    setup(false, 350);
    VideoReceiveThreadProc(NULL);
    assert(!ended && !probeCount && polls == 350);
    return 0;
}
