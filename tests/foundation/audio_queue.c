// SPDX-License-Identifier: GPL-3.0-or-later
// A virtual clock and synthetic bytes, with the same queue and codec as the Switch.
#include "Limelight-internal.h"
#include <rs.h>
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>

CONNECTION_LISTENER_CALLBACKS ListenerCallbacks;
int AppVersionQuad[4] = {7, 1, 450, -1};
int AudioPacketDuration;
static uint64_t nowUs;
static RTP_AUDIO_QUEUE queue;
static unsigned played, concealed, immediate;
uint64_t PltGetMicroseconds(void) { return nowUs; }

enum { BYTES = 64, EXTRA = 16 };
static uint8_t value(unsigned seq, unsigned i) { return (uint8_t)(17 * seq + 3 * i); }

static void collect(PRTP_PACKET p, uint16_t length) {
    unsigned seq = 4 + played++;
    if (!length) {
        assert(seq == 10);
        ++concealed;
        return;
    }
    assert(length == sizeof(*p) + BYTES);
    assert(p->sequenceNumber == (uint16_t)seq);
    assert(p->timestamp == seq * AudioPacketDuration);
    for (int i = 0; i < BYTES; ++i)
        assert(((uint8_t*)(p + 1))[i] == value(seq, i));
}

static void feed(PRTP_PACKET p, uint16_t len, uint64_t us) {
    assert(us >= nowUs);
    nowUs = us;
    int ret = RtpaAddPacket(&queue, p, len);
    assert(!RTPQ_PACKET_CONSUMED(ret));
    if (RTPQ_HANDLE_NOW(ret)) {
        ++immediate;
        collect(p, len);
    } else if (RTPQ_PACKET_READY(ret)) {
        uint16_t size;
        PRTP_PACKET item;
        while ((item = RtpaGetQueuedPacket(&queue, EXTRA, &size))) {
            collect((PRTP_PACKET)((uint8_t*)item + EXTRA), size);
            free(item);
        }
    }
}

static void data(unsigned seq, uint64_t us) {
    struct { RTP_PACKET h; uint8_t body[BYTES]; } p = {
        .h = {.header = 0x80, .packetType = 97, .sequenceNumber = seq,
              .timestamp = seq * AudioPacketDuration, .ssrc = 9}
    };
    for (int i = 0; i < BYTES; ++i) p.body[i] = value(seq, i);
    feed(&p.h, sizeof(p), us);
}

static void parity(uint64_t us) {
    struct { RTP_PACKET h; AUDIO_FEC_HEADER fec; uint8_t body[BYTES]; } p = {
        .h = {.header = 0x80, .packetType = 127},
        .fec = {.payloadType = 97, .baseSequenceNumber = BE16(8),
                .baseTimestamp = BE32(8 * AudioPacketDuration), .ssrc = BE32(9)}
    };
    uint8_t raw[RTPA_TOTAL_SHARDS][BYTES];
    uint8_t* shards[RTPA_TOTAL_SHARDS];
    for (int i = 0; i < RTPA_TOTAL_SHARDS; ++i) {
        shards[i] = raw[i];
        for (int j = 0; j < BYTES; ++j) raw[i][j] = value(8 + i, j);
    }
    assert(reed_solomon_encode(queue.rs, shards, RTPA_TOTAL_SHARDS, BYTES) == 0);
    memcpy(p.body, shards[RTPA_DATA_SHARDS], BYTES);
    feed(&p.h, sizeof(p), us);
}

static uint64_t start(unsigned duration, bool reordered) {
    nowUs = played = concealed = immediate = 0;
    AudioPacketDuration = duration;
    const uint64_t step = duration * 1000;
    RtpaInitializeQueue(&queue);
    data(0, 0); // Synchronize at the next block.
    for (int i = 4; i < 8; ++i) data(i, i * step);
    assert(played == 4 && immediate == 4 && !concealed && !queue.synchronizing);
    if (reordered) data(7, 7 * step + 500);
    assert(queue.receivedOosData == reordered);
    return step;
}

static void trial(unsigned duration, bool reordered, unsigned lateUs, bool recover) {
    const uint64_t step = start(duration, reordered);
    data(8, 8 * step);
    data(9, 9 * step);
    // Missing packet 10. The first packet of the next block arrives before parity.
    data(11, 11 * step);
    assert(played == 6 && immediate == 6);
    data(12, 12 * step + lateUs);
    assert(played == (recover ? 6 : 9));
    parity(12 * step + lateUs);
    RTP_AUDIO_STATS stats = {0};
    RtpaGetStats(&queue, &stats);
    assert(played == 9 && concealed == !recover);
    assert(stats.packetCountFecRecovered == recover && stats.packetCountFecFailed == !recover);
    for (int i = 13; i < 16; ++i) data(i, i * step + lateUs);
    assert(played == 12 && immediate == 9 && !queue.blockHead);
    RtpaCleanupQueue(&queue);
}

static void absent(unsigned duration) {
    // The block remains incomplete. Stop waiting as later packets cross the deadline.
    const uint64_t step = start(duration, true);
    data(8, 8 * step);
    data(9, 9 * step);
    data(11, 11 * step);
    for (int i = 12; i < 16; ++i) {
        data(i, i * step);
        assert(played == ((i - 12) * step <= 10000 ? 6 : (unsigned)i - 3));
    }
    assert(played == 12 && concealed == 1 && !queue.blockHead);
    RtpaCleanupQueue(&queue);
}

static void delayed(unsigned duration, unsigned hole) {
    const uint64_t step = start(duration, true);
    for (unsigned i = 8; i < 13; ++i)
        if (i != hole) data(i, i * step);
    assert(played == hole - 4 && immediate == played);
    data(hole, 12 * step + 1000);
    // Return the contiguous suffix in the same receive iteration, even
    // when packet 12 was already buffered in the following block.
    assert(played == 9 && !concealed);
    for (unsigned i = 13; i < 16; ++i) data(i, i * step);
    assert(played == 12 && !queue.blockHead);
    RtpaCleanupQueue(&queue);
}

static void permutations(unsigned duration) {
    // Every arrival order within one complete block, including two holes.
    for (unsigned order = 0; order < 256; ++order) {
        unsigned seen = 0;
        for (int i = 0; i < 4; ++i) seen |= 1u << ((order >> (2 * i)) & 3);
        if (seen != 15) continue;
        uint64_t step = start(duration, false);
        seen = 0;
        for (int i = 0; i < 4; ++i) {
            unsigned pos = (order >> (2 * i)) & 3;
            data(8 + pos, (8 + i) * step);
            seen |= 1u << pos;
            unsigned ready = 0;
            while (seen & (1u << ready)) ++ready;
            assert(played == 4 + ready && !concealed);
        }
        assert(!queue.blockHead);
        RtpaCleanupQueue(&queue);
    }
}

int main(void) {
    for (int d = 5; d <= 10; d += 5) {
        trial(d, false, 0, false); // Fast recovery on a link with no reordering.
        trial(d, true, 0, true);
        trial(d, true, 6000, true);
        trial(d, true, 10000, true);
        trial(d, true, 10001, false);
        absent(d);
        permutations(d);
        for (unsigned hole = 8; hole < 12; ++hole) delayed(d, hole);
        const uint64_t step = start(d, true);
        for (unsigned i = 8; i < 65552; ++i) data(i, i * step);
        assert(played == 65548 && immediate == played && !concealed && !queue.blockHead);
        RtpaCleanupQueue(&queue);
    }
}
