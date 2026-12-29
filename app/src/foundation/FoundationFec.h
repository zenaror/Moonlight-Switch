// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Set before each handshake. Only include the preference in SDP when active.
void foundationFecRequest(bool automatic);
const char* foundationFecPreference(void);
void foundationFecConfigure(bool supported);
bool foundationFecActive(void);
void foundationFecBlock(uint32_t frame, unsigned block, unsigned data, unsigned received, unsigned percentage);
// The queue skipped an entire block. Its packet count is unknown.
void foundationFecBlockGap(uint32_t frame, unsigned block);
bool foundationFecSummary(uint64_t nowMs, uint32_t words[3]);
unsigned foundationFecPercentage(void);
uint64_t foundationFecWindow(void);
// Frame numbers skipped between observed FEC blocks. Missing frames have
// unknown packet counts and are not added to the packet-loss estimate.
uint32_t foundationFecFrameGaps(void);
// Read both packet counts and the missing-frame-or-block flag from one snapshot.
uint64_t foundationFecReadWindow(bool* hasGap);
// Weighted missing data before recovery, in hundredths of one percent.
// Returns -1 until a complete sample has been observed in this connection.
int foundationFecSessionLoss(void);
#ifdef __cplusplus
}
#endif
