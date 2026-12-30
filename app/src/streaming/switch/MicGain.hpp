// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace headset {
// One gain per 20 ms mono block. A peak limits the entire block before it
// reaches Opus. Return to the chosen level gradually instead of clipping
// individual samples. Zero dB bypasses processing bit for bit.
class MicGain {
    static constexpr int unit = 4096;
    int requested = 0, target = unit, applied = unit;
public:
    int process(int16_t* samples, int count, int peak, int db) {
        db = std::clamp(db, -20, 20);
        if (db != requested) {
            requested = db;
            target = int(std::lround(std::pow(10.0, db / 20.0) * unit));
            applied = target;
        }
        if (!requested) return peak;
        const int ceiling = peak ? (32767 * unit) / peak : target;
        applied = std::min(ceiling, applied + (target - applied + 7) / 8);
        // |sample| <= 32768 and the maximum multiplier is 10 * unit.
        for (int i = 0; i < count; ++i)
            samples[i] = int16_t((int(samples[i]) * applied) / unit);
        return (peak * applied) / unit;
    }
};
}
