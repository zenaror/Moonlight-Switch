// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>

namespace vplus {
// The first pad owns the chord and direction. The game never sees the
// selection stick on exit. A disconnected pad cancels the pending action.
class QuickWheel {
    using Clock = std::chrono::steady_clock;
    enum class Phase { Wait, Ready, Open, Release };
    Phase phase = Phase::Wait;
    Clock::time_point released{};
    int choice = -1;

    static int sector(float x, float y) {
        if (std::max(std::abs(x), std::abs(y)) < .50f) return -1;
        if (std::abs(x) > std::abs(y)) return x > 0 ? 1 : 3;
        return y > 0 ? 2 : 0;
    }
public:
    bool visible() const { return phase == Phase::Open; }
    bool centering() const { return phase == Phase::Release; }
    bool blocking() const { return visible() || centering(); }
    int selected() const { return choice; }
    void cancel() { phase = Phase::Wait; choice = -1; }

    int update(bool left, bool right, float x, float y, bool back, Clock::time_point now) {
        if (blocking() && back) {
            cancel();
            return -1;
        }
        if (phase == Phase::Wait) {
            if (!left && !right) phase = Phase::Ready;
            return -1;
        }
        if (phase == Phase::Ready && left && right) {
            if (back) {
                cancel();
                return -1;
            }
            phase = Phase::Open;
        }
        if (phase == Phase::Open) {
            // Confirm the last highlighted item. A D-pad direction and the
            // stick clicks may all go up in the same HID report. Centering
            // while still holding the chord always clears the highlight.
            if (left && right) choice = sector(x, y);
            else {
                released = now;
                phase = Phase::Release;
            }
        }
        if (centering() && !left && !right) {
            // Don't leave a drifting stick in charge of unlocking the game,
            // or fire a pending shortcut after a prolonged pause.
            if (now < released || now - released >= std::chrono::milliseconds(1500)) {
                cancel();
                return -1;
            }
            if (!(std::abs(x) < .30f && std::abs(y) < .30f)) return -1;
            const int action = choice;
            phase = Phase::Ready;
            choice = -1;
            return action;
        }
        return -1;
    }
};
}
