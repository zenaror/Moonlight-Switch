// SPDX-License-Identifier: GPL-3.0-or-later
#include "Limelight-internal.h"
#include "../../app/src/foundation/FrameBytes.h"
#include <string.h>
#undef NDEBUG
#include <assert.h>

// Model the data-only list assembled by the pinned RTP queue.
static uint8_t raw[3][1408];
static RTPV_QUEUE_ENTRY entries[3];
static RTPV_QUEUE_LIST list;

static void setup(unsigned count, unsigned tail) {
    assert(count && count <= 3);
    memset(entries, 0, sizeof(entries));
    memset(raw, 0, sizeof(raw));
    list = (RTPV_QUEUE_LIST){&entries[0], &entries[count - 1], count};
    for (unsigned i = 0; i < count; ++i) {
        RTPV_QUEUE_ENTRY* e = &entries[i];
        e->prev = i ? &entries[i - 1] : NULL;
        e->next = i + 1 < count ? &entries[i + 1] : NULL;
        e->length = sizeof(raw[i]);
        e->packet = (PRTP_PACKET)raw[i];
        e->packet->header = FLAG_EXTENSION;
        NV_VIDEO_PACKET* nv = (PNV_VIDEO_PACKET)(raw[i] + MAX_RTP_HEADER_SIZE);
        nv->frameIndex = 44;
        nv->flags = FLAG_CONTAINS_PIC_DATA;
        if (!i) nv->flags |= FLAG_SOF;
        if (i + 1 == count) nv->flags |= FLAG_EOF;
        nv->multiFecBlocks = ((count - 1) << 6) | (i << 4);
    }
    uint8_t* h = raw[0] + MAX_RTP_HEADER_SIZE + sizeof(NV_VIDEO_PACKET);
    h[0] = 1;
    h[3] = 2;
    h[4] = (uint8_t)tail;
    h[5] = (uint8_t)(tail >> 8);
}

static void sample(uint64_t us) {
    list.tail->receiveTimeUs = us;
    foundationObserveFrame(&list, 1392);
}

static int rate(void) {
    foundationResetFrameBytes();
    sample(1);
    for (int i = 1; i <= 60; ++i) sample(1 + i * 1000000 / 60);
    return foundationFrameKbps(1000001);
}

int main(void) {
    setup(1, 58);
    assert(rate() == 24); // 50 useful bytes per frame, even with trailing zeroes
    list.head->length = 32 + 58;
    assert(rate() == 24); // unpadded
    list.head->length--;
    assert(rate() == -1);
    setup(1, 8);
    assert(rate() == -1);
    setup(1, 1376);
    assert(rate() == 656);
    setup(1, 1377);
    assert(rate() == -1);
    setup(2, 1);
    assert(rate() == 657);
    setup(3, 1376);
    assert(rate() == 1977);
    list.tail->isParity = true;
    assert(rate() == -1);
    list.tail->isParity = false;
    ((PNV_VIDEO_PACKET)(raw[2] + MAX_RTP_HEADER_SIZE))->frameIndex++;
    assert(rate() == -1);
    setup(1, 64);
    raw[0][32] = 0x81;
    assert(rate() == -1);
    list.head->length = 39;
    assert(rate() == -1);

    foundationResetFrameBytes();
    setup(1, 1258);
    const uint64_t base = (uint64_t)UINT32_MAX * 1000 - 1500000;
    sample(base);
    assert(foundationFrameKbps(base) == -1);
    sample(base + 1000000);
    assert(foundationFrameKbps(base + 2000000) == 10); // millisecond wrap
    assert(foundationFrameKbps(base + 3001000) == -1); // stale
    setup(1, 0);
    sample(base + 1500000);
    setup(1, 1258);
    sample(base + 2000000);
    assert(foundationFrameKbps(base + 2000000) == -1); // incomplete window
    sample(base + 3000000);
    assert(foundationFrameKbps(base + 3000000) == 10);
    sample(base + 7000000);
    assert(foundationFrameKbps(base + 7000000) == -1);
    sample(1);
    sample(1000001);
    assert(foundationFrameKbps(1000001) == 10);
    foundationResetFrameBytes();
    assert(foundationFrameKbps(1000001) == -1);
    return 0;
}
