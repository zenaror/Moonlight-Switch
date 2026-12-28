// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Touchpad.h"
#include <Limelight.h>
#include <algorithm>
#include <cmath>

namespace foundation {
// Assemble one snapshot per poll. Only an accepted frame changes the set of
// contacts the host knows about. Keep reliable lifts ahead of slot reuse.
class TouchpadState {
  public:
    TouchpadState(uint16_t widthMm, uint16_t heightMm) : width(widthMm), height(heightMm) {}

    void begin() {
        count = heldCount;
        for (unsigned i = 0; i < count; ++i) {
            frame[i] = held[i];
            frame[i].event = LI_TOUCH_EVENT_UP;
        }
    }

    void contact(uint32_t id, float x, float y) {
        if (!std::isfinite(x) || !std::isfinite(y)) return;
        unsigned i = 0;
        while (i < count && frame[i].id != id) ++i;
        if (i == FOUNDATION_PAD_MAX) return;
        if (i < count && frame[i].event != LI_TOUCH_EVENT_UP) return;
        if (i == count) ++count;
        frame[i] = {id, coordinate(x), coordinate(y),
                    uint8_t(i < heldCount ? LI_TOUCH_EVENT_MOVE : LI_TOUCH_EVENT_DOWN)};
    }

    void submit() {
        if (pending) { cancel(); return; }
        if (!count) return;
        if (foundationSendTouchpad(frame, count, width, height) != 0) {
            // A missed lift plus a reused ID could otherwise look like a drag.
            for (unsigned i = 0; i < heldCount; ++i)
                if (frame[i].event == LI_TOUCH_EVENT_UP) pending = true;
            return;
        }
        heldCount = 0;
        for (unsigned i = 0; i < count; ++i)
            if (frame[i].event != LI_TOUCH_EVENT_UP) held[heldCount++] = frame[i];
    }

    void cancel() {
        if (!heldCount) return;
        for (unsigned i = 0; i < heldCount; ++i) held[i].event = LI_TOUCH_EVENT_CANCEL;
        if (foundationSendTouchpad(held, heldCount, width, height) == 0) reset();
        else pending = true;
    }

    bool cancelling() const { return pending; }
    void reset() {
        count = heldCount = 0;
        pending = false;
    }

  private:
    static uint16_t coordinate(float value) {
        return uint16_t(std::clamp(value, 0.f, 1.f) * 65535.f + 0.5f);
    }

    const uint16_t width, height;
    FoundationContact held[FOUNDATION_PAD_MAX]{}, frame[FOUNDATION_PAD_MAX]{};
    unsigned heldCount = 0, count = 0;
    bool pending = false;
};
}
