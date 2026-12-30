// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

// ControlStream.c updates this counter after the depacketizer delivers a
// complete frame. Only the video receive thread reads it through this hook.
uint32_t foundationLastCompleteFrame(void);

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

static inline FoundationVideoAction foundationPollVideo(FoundationVideoProgress* p,
        uint64_t nowMs, uint32_t completeFrame, unsigned timeoutMs) {
    // Don't count suspension or a scheduler pause against a healthy stream.
    if (!p->initialized || nowMs < p->lastPollMs || nowMs - p->lastPollMs > 1000 ||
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
