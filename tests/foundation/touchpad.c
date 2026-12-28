// SPDX-License-Identifier: GPL-3.0-only
// Exercise the same serializer as InputStream.c without opening a connection.
#include <Limelight.h>
#include <assert.h>
#include <endian.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>

#define BE32 htobe32
#define LE32 htole32
#define LE16 htole16
enum { CTRL_CHANNEL_TOUCH = 1, ENET_PACKET_FLAG_RELIABLE = 1, LBQ_SUCCESS = 0 };
typedef struct {
    int entry, channelId, enetPacketFlags;
    union {
        struct { uint32_t size, magic; } header;
        uint8_t foundationPad[76];
    } packet;
} Holder, *PPACKET_HOLDER;
static Holder storage;
static atomic_bool initialized;
static unsigned SunshineFeatureFlags;
static int packetQueue, freed, offered;

static Holder* allocatePacketHolder(int extra) {
    assert(extra == 0);
    memset(&storage, 0xee, sizeof(storage));
    return &storage;
}
static void freePacketHolder(Holder* item) { assert(item == &storage); ++freed; }
static int LbqOfferQueueItem(int* q, Holder* item, int* entry) {
    assert(q == &packetQueue && item == &storage && entry == &item->entry);
    ++offered;
    return *q;
}
#include "../../app/src/foundation/Touchpad.inc"

int main(void) {
    FoundationContact contacts[5] = {{0x12345678, 0xabcd, 0xffff, LI_TOUCH_EVENT_DOWN}};
    assert(foundationSendTouchpad(contacts, 1, 137, 77) == LI_ERR_UNSUPPORTED);
    initialized = true;
    assert(foundationSendTouchpad(contacts, 1, 137, 77) == LI_ERR_UNSUPPORTED);
    SunshineFeatureFlags = FOUNDATION_PAD_FRAMES;
    assert(foundationSendTouchpad(NULL, 1, 137, 77) < 0);
    assert(foundationSendTouchpad(contacts, 6, 137, 77) < 0);
    assert(!offered);
    assert(!foundationSendTouchpad(contacts, 1, 137, 77));
    const uint8_t expected[76] = {
        0,0,0,72, 10,0,0,0x55, 1,0,0xff,0xff, 137,0,77,0,
        1,0,0,0, 0x78,0x56,0x34,0x12, 0xcd,0xab,0xff,0xff
    };
    assert(!memcmp(storage.packet.foundationPad, expected, sizeof(expected)));
    assert(storage.channelId == CTRL_CHANNEL_TOUCH && storage.enetPacketFlags);
    for (int i = 0; i < 5; ++i)
        contacts[i] = (FoundationContact){i, i * 100, i * 200, LI_TOUCH_EVENT_MOVE};
    assert(!foundationSendTouchpad(contacts, 5, 137, 77));
    assert(!storage.enetPacketFlags && storage.packet.foundationPad[8] == 5);
    assert(storage.packet.foundationPad[68] == 4);
    assert(storage.packet.foundationPad[74] == 0x20 && storage.packet.foundationPad[75] == 3);
    contacts[4].event = LI_TOUCH_EVENT_UP;
    assert(!foundationSendTouchpad(contacts, 5, 137, 77) && storage.enetPacketFlags);
    packetQueue = -2;
    contacts[4].event = LI_TOUCH_EVENT_CANCEL;
    assert(foundationSendTouchpad(contacts, 5, 137, 77) == -2);
    assert(freed == 1 && offered == 4 && storage.enetPacketFlags);
}
