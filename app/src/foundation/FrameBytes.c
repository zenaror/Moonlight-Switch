// SPDX-License-Identifier: GPL-3.0-or-later
#include "FrameBytes.h"
#include "Limelight-internal.h"
#include <limits.h>
#include <stdatomic.h>

// One video producer publishes at most once per second. The high word holds
// monotonic milliseconds and the low word holds kbps + 1 (zero is unknown).
static _Atomic uint64_t published;
static uint64_t startUs, totalBytes;
static bool incomplete;

void foundationResetFrameBytes(void) {
    startUs = totalBytes = 0;
    incomplete = false;
    atomic_store_explicit(&published, 0, memory_order_relaxed);
}

// Foundation's short header gives the useful length of the final fragment.
// All earlier data fragments fill the negotiated packet size. The completed
// list is already ordered, with duplicates and parity removed by common-c.
static uint32_t frameBytes(const RTPV_QUEUE_LIST* packets, int packetSize) {
    const int nvSize = (int)sizeof(NV_VIDEO_PACKET);
    const int transport = MAX_RTP_HEADER_SIZE + nvSize;
    const int frameHeader = 8;
    // Up to four FEC blocks, each with a 10-bit data count.
    if (!packets->count || packets->count > 4 * 1023 || packetSize > UINT16_MAX ||
        packetSize <= nvSize + frameHeader) return 0;
    const RTPV_QUEUE_ENTRY* first = packets->head;
    const RTPV_QUEUE_ENTRY* last = packets->tail;
    if (!first || !last || !first->packet || !last->packet || first->isParity || last->isParity ||
        (first == last) != (packets->count == 1) || first->length < transport + frameHeader ||
        last->length <= transport || !(first->packet->header & FLAG_EXTENSION) ||
        !(last->packet->header & FLAG_EXTENSION)) return 0;

    const int capacity = packetSize - nvSize;
    const int received = last->length - transport;
    if (received > capacity || (first != last && first->length - transport != capacity)) return 0;
    const NV_VIDEO_PACKET* a = (const NV_VIDEO_PACKET*)((const uint8_t*)first->packet + MAX_RTP_HEADER_SIZE);
    const NV_VIDEO_PACKET* b = (const NV_VIDEO_PACKET*)((const uint8_t*)last->packet + MAX_RTP_HEADER_SIZE);
    if (a->frameIndex != b->frameIndex || !(a->flags & FLAG_SOF) || !(b->flags & FLAG_EOF) ||
        (a->multiFecBlocks & 0x30) || (a->multiFecBlocks >> 6) != (b->multiFecBlocks >> 6) ||
        ((b->multiFecBlocks >> 4) & 3) != (b->multiFecBlocks >> 6)) return 0;

    const uint8_t* h = (const uint8_t*)(a + 1);
    if (h[0] != 1 || (h[3] != 1 && h[3] != 2 && h[3] != 4 && h[3] != 5)) return 0;
    const int tail = h[4] | (h[5] << 8);
    if (!tail || tail > received || (first == last && tail <= frameHeader)) return 0;
    return (packets->count - 1) * (uint32_t)capacity + tail - frameHeader;
}

void foundationObserveFrame(const RTPV_QUEUE_LIST* packets, int packetSize) {
    // Use the existing receive timestamp of the final block. Never sample
    // the clock per packet or scan the bitstream for trailing zeroes.
    const uint64_t now = packets && packets->tail ? packets->tail->receiveTimeUs : 0;
    if (!startUs || now < startUs || now - startUs > 3000000) {
        foundationResetFrameBytes();
        startUs = now;
        return;
    }

    const uint32_t bytes = frameBytes(packets, packetSize);
    if (!bytes) incomplete = true;
    totalBytes += bytes;
    const uint64_t elapsed = now - startUs;
    if (elapsed < 1000000) return;
    const uint64_t kbps = totalBytes * 8000 / elapsed;
    uint64_t sample = 0;
    if (!incomplete && kbps <= INT_MAX) {
        sample = ((now / 1000) << 32) | (kbps + 1);
    }
    atomic_store_explicit(&published, sample, memory_order_relaxed);
    startUs = now;
    incomplete = false;
    totalBytes = 0;
}

int foundationFrameKbps(uint64_t nowUs) {
    const uint64_t sample = atomic_load_explicit(&published, memory_order_relaxed);
    const uint32_t ageMs = (uint32_t)(nowUs / 1000) - (uint32_t)(sample >> 32);
    if (!sample || ageMs > 2000) return -1;
    return (int)((uint32_t)sample - 1);
}
