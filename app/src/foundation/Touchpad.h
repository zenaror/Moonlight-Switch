// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>
#define FOUNDATION_PAD_FRAMES 0x20
#define FOUNDATION_PAD_MAX 5
typedef struct {
    uint32_t id;
    uint16_t x, y;
    uint8_t event;
} FoundationContact;
#ifdef __cplusplus
extern "C" {
#endif
int foundationSendTouchpad(const FoundationContact* contacts, unsigned count,
                           uint16_t widthMm, uint16_t heightMm);
#ifdef __cplusplus
}
#endif
