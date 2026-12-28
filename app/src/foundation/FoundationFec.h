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
bool foundationFecSummary(uint64_t nowMs, uint32_t words[3]);
unsigned foundationFecPercentage(void);
uint64_t foundationFecWindow(void);
// Weighted missing data before recovery, in hundredths of one percent.
// Returns -1 until a complete sample has been observed in this connection.
int foundationFecSessionLoss(void);
#ifdef __cplusplus
}
#endif
