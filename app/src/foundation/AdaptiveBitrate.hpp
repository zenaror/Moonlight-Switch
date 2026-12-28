// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace foundation {
// One window per second. A quiet desktop is not a slow decoder.
struct Window {
    unsigned received, lost;
    float incomingFps, decodedFps, decodeMs;
    bool poor;
    bool recoveringPackets = false;
};

class AdaptiveBitrate {
    unsigned unstable = 0, stable = 0, cooldown = 0;
public:
    void reset() { *this = {}; }

    int next(int current, int ceiling, int fps, const Window& w) {
        if (current < 500 || ceiling < 500 || fps <= 0) return current;
        if (cooldown) { --cooldown; return current; }
        if (w.received < 5 && !w.lost) {
            stable = unstable = 0;
            return current;
        }
        const auto total = double(w.received) + w.lost;
        const bool overload = w.incomingFps > fps * .8f &&
            (w.decodeMs > 1000.f / fps || w.decodedFps < w.incomingFps * .90f);
        const bool severe = w.lost >= 3 && w.lost / total >= .05;
        if (severe || w.poor || overload || (w.lost && w.lost / total >= .015)) {
            stable = 0;
            ++unstable;
            if (severe || unstable >= 2) {
                unstable = 0;
                cooldown = 2;
                const int floor = std::min(2000, ceiling);
                return std::min(current, std::max(floor, current * (severe ? 70 : 90) / 100));
            }
        } else {
            unstable = 0;
            if (w.lost || w.received < unsigned(fps / 2) || !std::isfinite(w.decodeMs) ||
                w.decodeMs > 900.f / fps) stable = 0;
            else if (w.recoveringPackets) stable = 0;
            else if (++stable >= 5) {
                stable = 0;
                return std::min(ceiling, current + std::max(100, current / 20));
            }
        }
        return current;
    }
};
}
