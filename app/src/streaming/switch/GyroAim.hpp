// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "StreamTools.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace vplus {
// The Switch input backend supplies rad/s, already rotated for the user's
// Joy-Con orientation. Sample and consume on the Borealis input thread.
// Only player one's gyro is replaced. Leave the physical sticks untouched.
class GyroAim {
    using Clock = std::chrono::steady_clock;
    Aim prefs;
    float horizontal = 0, vertical = 0, fractionX = 0, fractionY = 0;
    Clock::time_point time{}, previous{};
    bool fresh = false;

    static float filter(float x) {
        constexpr float deadZone = .015f;
        if (!std::isfinite(x)) return 0;
        return std::copysign(std::clamp(std::abs(x) - deadZone, 0.f, 12.f), x);
    }
    static int pixels(float speed, float scale, float& partial) {
        partial += speed * scale;
        const int integral = int(partial);
        partial -= integral;
        return integral;
    }
public:
    struct Delta { int x = 0, y = 0; };
    bool local() const { return prefs.mode != AimMode::Native; }
    void reset() {
        fresh = false;
        time = previous = {};
        fractionX = fractionY = 0;
    }
    void configure(Aim value) {
        prefs = value.valid() ? value : Aim{};
        reset();
    }
    void sample(float pitch, float yaw, float roll, Clock::time_point now) {
        // Borealis reports (X, Z, -Y) in handheld mode. The menu names
        // the physical Switch axes. Keep the sensor direction here.
        const float turn = prefs.horizontalAxis == HorizontalAxis::Y ? -roll : yaw;
        horizontal = filter(turn);
        vertical = filter(pitch);
        time = now;
        fresh = true;
    }
    Delta apply(bool held, float& stickX, float& stickY, Clock::time_point now) {
        if (!local() || !held || !fresh || now < time || now - time > std::chrono::milliseconds(80)) {
            reset();
            return {};
        }
        fresh = false;
        const float factor = prefs.sensitivity / 100.f;
        // Reverse only the synthetic motion, before adding the player's stick.
        const float dx = (prefs.invert & Aim::InvertX) ? horizontal : -horizontal;
        const float dy = (prefs.invert & Aim::InvertY) ? vertical : -vertical;
        if (prefs.mode == AimMode::Stick) {
            stickX = std::clamp(stickX + dx * factor * .65f, -1.f, 1.f);
            stickY = std::clamp(stickY + dy * factor * .65f, -1.f, 1.f);
            return {};
        }
        const auto last = previous;
        previous = time;
        if (last == Clock::time_point{} || last >= time || time - last > std::chrono::milliseconds(80)) {
            fractionX = fractionY = 0;
            return {};
        }
        const float seconds = std::chrono::duration<float>(time - last).count();
        const float scale = 800.f * factor * std::min(seconds, .04f);
        return {pixels(dx, scale, fractionX), pixels(dy, scale, fractionY)};
    }
};
}
