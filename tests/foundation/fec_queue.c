// SPDX-License-Identifier: GPL-3.0-or-later
// Feed the pinned, patched common-c queue, including its actual block transitions.
#include "Limelight-internal.h"
#include "FoundationFec.h"
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>

int AppVersionQuad[4] = {7, 1, 450, -1};
int NegotiatedVideoFormat = VIDEO_FORMAT_H265;
STREAM_CONFIGURATION StreamConfig;
CONNECTION_LISTENER_CALLBACKS ListenerCallbacks;
static RTP_VIDEO_QUEUE queue;
static unsigned seq, delivered, lost;
static uint32_t out[3];

bool isReferenceFrameInvalidationEnabled(void) { return false; }
void connectionSawFrame(uint32_t frame) {}
void connectionSendFrameFecStatus(PSS_FRAME_FEC_STATUS status) {}
void notifyFrameLost(unsigned frame, bool speculative) {
    assert(!speculative);
    ++lost;
}
uint64_t PltGetMicroseconds(void) { return 10000 + seq; }
void queueRtpPacket(PRTPV_QUEUE_ENTRY entry) {
    assert(entry && !entry->isParity);
    ++delivered;
    free(entry->packet);
}

static void block(uint32_t frame, unsigned index, unsigned blocks, unsigned data, unsigned sent) {
    const int length = StreamConfig.packetSize + MAX_RTP_HEADER_SIZE;
    for (unsigned i = 0; i < sent; ++i) {
        uint8_t* mem = calloc(1, length + sizeof(RTPV_QUEUE_ENTRY));
        assert(mem);
        PRTP_PACKET rtp = (PRTP_PACKET)mem;
        rtp->header = 0x80 | FLAG_EXTENSION;
        rtp->sequenceNumber = (uint16_t)(seq + i);
        rtp->timestamp = frame * 1500;
        NV_VIDEO_PACKET* nv = (NV_VIDEO_PACKET*)(mem + MAX_RTP_HEADER_SIZE);
        nv->streamPacketIndex = LE32((seq + i) << 8);
        nv->flags = FLAG_CONTAINS_PIC_DATA | (!i ? FLAG_SOF : 0) | (i + 1 == data ? FLAG_EOF : 0);
        nv->multiFecFlags = 0x10;
        nv->multiFecBlocks = (index << 4) | ((blocks - 1) << 6);
        nv->frameIndex = LE32(frame);
        nv->fecInfo = LE32((data << 22) | (i << 12));
        if (RtpvAddPacket(&queue, rtp, length, (PRTPV_QUEUE_ENTRY)(mem + length)) == RTPF_RET_REJECTED)
            free(mem);
    }
    seq += data;
}

static void start(bool enabled) {
    StreamConfig.packetSize = 1392;
    seq = 1;
    delivered = lost = 0;
    foundationFecConfigure(enabled);
    RtpvInitializeQueue(&queue);
    assert(!foundationFecSummary(0, out));
    block(1, 0, 1, 5, 5);
}

// Unprotected blocks of 200 data shards on a large frame. Remove an entire
// block or just one of its packets. Both cases prevent frame delivery.
static void trial(unsigned blocks, unsigned omit, bool whole, bool enabled) {
    start(enabled);
    for (unsigned i = 0; i < blocks; ++i)
        block(2, i, blocks, 200, i != omit ? 200 : whole ? 0 : 199);
    block(3, 0, 1, 7, 7);
    bool send = foundationFecSummary(1000, out);
    bool gap = false;
    uint64_t sample = foundationFecReadWindow(&gap);
    unsigned known = 12 + 200 * (omit + !whole);
    assert(delivered == 12 && lost == 1);
    if (enabled) {
        assert((sample >> 32) == known && (unsigned)sample == !whole);
        assert(send == !whole && gap == whole && !foundationFecFrameGaps());
        assert(foundationFecSessionLoss() == (whole ? 0 : (10000 + known / 2) / known));
        block(4, 0, 1, 3, 3);
        assert(foundationFecSummary(2000, out));
        assert(out[0] == 2 && out[1] == 3 && out[2] == 0);
        assert(foundationFecReadWindow(&gap) == (UINT64_C(3) << 32) && !gap);
    } else {
        assert(!send && !sample && !gap && !foundationFecFrameGaps());
    }
    RtpvCleanupQueue(&queue);
}

static void boundaries(void) {
    bool gap;
    // The start of a frame falls in the previous window. When a later
    // block arrives out of order, its predecessor has no observed size.
    start(true);
    block(2, 0, 3, 200, 200);
    assert(foundationFecSummary(1000, out) && out[1] == 205);
    block(2, 1, 3, 200, 0);
    block(2, 2, 3, 200, 200);
    assert(!foundationFecSummary(2000, out));
    assert(!foundationFecReadWindow(&gap) && gap);
    block(3, 0, 1, 2, 2);
    assert(foundationFecSummary(3000, out) && out[0] == 3 && out[1] == 2 && !out[2]);
    assert(foundationFecReadWindow(&gap) && !gap && !foundationFecFrameGaps());
    RtpvCleanupQueue(&queue);

    // A missing tail followed by a whole missing frame, a missing first
    // block and a measurable partial loss. Only the missing frame is a
    // gap in frame indices. Still send the actual measured packet loss.
    start(true);
    block(2, 0, 2, 200, 200);
    block(2, 1, 2, 200, 0);
    block(3, 0, 1, 6, 0);
    block(4, 0, 2, 200, 0);
    block(4, 1, 2, 200, 200);
    block(5, 0, 1, 8, 7);
    block(6, 0, 1, 3, 3);
    assert(foundationFecSummary(1000, out));
    assert(out[0] == 1 && out[1] == 216 && out[2] == 1);
    assert(foundationFecReadWindow(&gap) && gap && foundationFecFrameGaps() == 1);
    assert(delivered == 8);
    RtpvCleanupQueue(&queue);
}

int main(void) {
    boundaries();
    for (unsigned count = 2; count <= 4; ++count) {
        for (unsigned i = 0; i < count; ++i) {
            trial(count, i, true, true);
            trial(count, i, false, true);
            trial(count, i, true, false);
            trial(count, i, false, false);
        }
    }
}
