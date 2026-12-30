// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

// ControlStream.c updates this counter after the depacketizer delivers a
// complete frame. Only the video receive thread reads it through this hook.
uint32_t foundationLastCompleteFrame(void);

enum { FOUNDATION_VIDEO_POLL_GAP_MS = 1000 };

typedef struct {
    uint64_t sinceMs, lastPollMs;
    uint32_t lastFrame;
    bool initialized, requestedIdr;
} FoundationVideoProgress;

typedef enum {
    FOUNDATION_VIDEO_WAIT,
    FOUNDATION_VIDEO_REQUEST_IDR,
    FOUNDATION_VIDEO_TIMEOUT
} FoundationVideoAction;

static inline FoundationVideoAction foundationPollVideoWithGap(FoundationVideoProgress* p,
        uint64_t nowMs, uint32_t completeFrame, unsigned timeoutMs, uint64_t maxGapMs) {
    if (!p->initialized || nowMs < p->lastPollMs || nowMs - p->lastPollMs > maxGapMs ||
            completeFrame != p->lastFrame) {
        p->initialized = true;
        p->lastFrame = completeFrame;
        p->sinceMs = nowMs;
        p->requestedIdr = false;
    }
    p->lastPollMs = nowMs;
    uint64_t idleMs = nowMs - p->sinceMs;
    if (idleMs >= timeoutMs) return FOUNDATION_VIDEO_TIMEOUT;
    if (idleMs >= timeoutMs / 2 && !p->requestedIdr) {
        p->requestedIdr = true;
        return FOUNDATION_VIDEO_REQUEST_IDR;
    }
    return FOUNDATION_VIDEO_WAIT;
}

// The receiver and renderer poll periodically. A long scheduling gap or
// suspension there is not evidence that the stream stopped progressing.
static inline FoundationVideoAction foundationPollVideo(FoundationVideoProgress* p,
        uint64_t nowMs, uint32_t completeFrame, unsigned timeoutMs) {
    return foundationPollVideoWithGap(p, nowMs, completeFrame, timeoutMs, FOUNDATION_VIDEO_POLL_GAP_MS);
}
