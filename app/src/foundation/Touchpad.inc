// SPDX-License-Identifier: GPL-3.0-only
// Foundation frame format from qiin2333/moonlight-common-c 39e442e1,
// Input.h and LiSendTouchpadFrameEvent in InputStream.c. Included in InputStream.c
// to share the ordered input queue and its packet pool.
#include "Touchpad.h"
int foundationSendTouchpad(const FoundationContact* contacts, unsigned count,
                           uint16_t widthMm, uint16_t heightMm) {
    if (!atomic_load_explicit(&initialized, memory_order_acquire) ||
        !(SunshineFeatureFlags & FOUNDATION_PAD_FRAMES)) return LI_ERR_UNSUPPORTED;
    if (!contacts || count > FOUNDATION_PAD_MAX) return -1;
    PPACKET_HOLDER holder = allocatePacketHolder(0);
    if (!holder) return -1;
    holder->channelId = CTRL_CHANNEL_TOUCH;
    holder->enetPacketFlags = count ? 0 : ENET_PACKET_FLAG_RELIABLE;
    uint8_t* frame = holder->packet.foundationPad;
    memset(frame, 0, 76);
    holder->packet.header.size = BE32(72);
    holder->packet.header.magic = LE32(0x5500000A);
    frame[8] = (uint8_t)count;
    uint16_t geometry[] = {LE16(LI_ROT_UNKNOWN), LE16(widthMm), LE16(heightMm)};
    memcpy(frame + 10, geometry, sizeof(geometry));
    for (unsigned i = 0; i < count; i++) {
        uint8_t* dst = frame + 16 + i * 12;
        dst[0] = contacts[i].event;
        if (dst[0] != LI_TOUCH_EVENT_MOVE) holder->enetPacketFlags = ENET_PACKET_FLAG_RELIABLE;
        uint32_t id = LE32(contacts[i].id);
        uint16_t xy[] = {LE16(contacts[i].x), LE16(contacts[i].y)};
        memcpy(dst + 4, &id, sizeof(id));
        memcpy(dst + 8, xy, sizeof(xy));
    }
    int err = LbqOfferQueueItem(&packetQueue, holder, &holder->entry);
    if (err != LBQ_SUCCESS) freePacketHolder(holder);
    return err;
}
