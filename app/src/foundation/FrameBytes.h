// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct _RTPV_QUEUE_LIST;
// The video queue is the only writer. Read the completed list before its
// entries are transferred to the depacketizer. This never changes a packet.
void foundationResetFrameBytes(void);
void foundationObserveFrame(const struct _RTPV_QUEUE_LIST* packets, int packetSize);
// Encoded bytes in completed frames after FEC. -1 means missing or stale.
int foundationFrameKbps(uint64_t nowUs);
#ifdef __cplusplus
}
#endif
