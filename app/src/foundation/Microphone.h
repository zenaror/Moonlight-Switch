// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define FOUNDATION_MIC_ENCRYPTION 0x08
void foundationMicRequest(bool enable);
bool foundationMicDescribe(const char* payload, bool encrypted);
bool foundationMicAvailable(void);
void foundationMicSetPort(uint16_t port);
bool foundationMicReady(void);
int foundationMicOpen(void);
int foundationMicSend(const unsigned char* data, int size);
void foundationMicClose(void);
#ifdef __cplusplus
}
#endif
