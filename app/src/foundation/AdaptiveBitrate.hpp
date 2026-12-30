// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace foundation {
enum class AbrMode { Off, Balanced, Quality, LowLatency };
struct AbrRange {
    int minimum, maximum;
    int base = 0;
};

// V+ uses the selected bitrate as a starting point, including after a manual
// override. The calling client supplies its own device and negotiated caps.
inline AbrRange abrRange(AbrMode mode, int base, int limit) {
    if (base < 500 || limit < 500) return {0, 0};
    base = std::min(base, limit);
    int floor = base;
    long long ceiling = base;
    switch (mode) {
        case AbrMode::Balanced:
            floor = std::max(3000, int(base * 3LL / 10));
            ceiling = base * 2LL;
            break;
        case AbrMode::Quality:
            floor = std::max(5000, base / 2);
            ceiling = base * 3LL / 2;
            break;
        case AbrMode::LowLatency:
            floor = 2000;
            ceiling = base * 6LL / 5;
            break;
        case AbrMode::Off: break;
    }
    return {std::min(base, floor), int(std::min<long long>(limit, ceiling)), base};
}

// One window per second. A quiet desktop is not a slow decoder.
struct Window {
    unsigned received, lost;
    float incomingFps, decodedFps, decodeMs;
    bool poor;
    bool recoveringPackets = false;
    uint64_t sampleMs = 1000;

    bool overloaded(int fps) const {
        return fps > 0 && incomingFps > fps * .8f &&
            (decodeMs > 1000.f / fps || decodedFps < incomingFps * .90f);
    }

    double intervalFps() const {
        return sampleMs ? 1000.0 * received / sampleMs : 0;
    }

    bool canIncrease(int fps) const {
        return fps > 0 && !lost && !poor && !recoveringPackets && !overloaded(fps) &&
            intervalFps() >= fps * .5 && std::isfinite(incomingFps) &&
            std::isfinite(decodedFps) && std::isfinite(decodeMs) &&
            incomingFps > 0 && decodedFps >= incomingFps * .90f &&
            decodeMs >= 0 && decodeMs <= 900.f / fps;
    }

    // A low frame rate can be intentional. Allow recovery up to the chosen
    // base, but require both the latest snapshot and the full measurement
    // interval to reach 90% of the requested cadence before probing higher.
    bool atCadence(int fps) const {
        const auto threshold = fps * .90f;
        return fps > 0 && incomingFps >= threshold && decodedFps >= threshold &&
            intervalFps() >= threshold;
    }
};

class AdaptiveBitrate {
    unsigned unstable = 0, stable = 0, cooldown = 0;
    unsigned quietWindows = 0, cadenceWait = 0;
    bool reduced = false;
public:
    void reset() { *this = {}; }

    // Evaluate the network and decoder every second. At the negotiated
    // ceiling the host cannot probe higher, so send one out of five clean
    // samples. Report losses and the first healthy window after them promptly.
    bool shouldReport(int current, AbrRange range, int fps, const Window& w,
                      bool reducing = false) {
        if (!w.canIncrease(fps)) {
            quietWindows = 0;
            const double frames = double(w.received) + w.lost;
            // Foundation v1 reduces only above 2% loss. A smaller gap must
            // not displace a local cut for decoder or connection pressure.
            if (reducing && (w.poor || w.overloaded(fps)) && w.lost * 50.0 <= frames)
                return false;
            return w.lost && w.lost * 200.0 >= frames;
        }
        // v1 can raise the target on a single clean report after a pause.
        // Keep loss reports above independent of this growth check.
        if (cadenceWait || !w.atCadence(fps)) {
            quietWindows = 0;
            return false;
        }
        if (current < range.maximum) {
            quietWindows = 0;
            return true;
        }
        if (quietWindows) {
            --quietWindows;
            return false;
        }
        quietWindows = 4;
        return true;
    }

    // Advance once per sample, before shouldReport(). Both controllers
    // require two clean full-rate samples after a slower source.
    int next(int current, AbrRange range, int fps, const Window& w, AbrMode mode) {
        if (mode == AbrMode::Off || current < 500 || range.minimum < 500 ||
            range.maximum < range.minimum || fps <= 0) return current;
        if (current > range.maximum) return range.maximum;
        const bool healthy = w.canIncrease(fps);
        if (!w.lost && !w.poor && !w.overloaded(fps) && !w.atCadence(fps))
            cadenceWait = 2;
        else if (cadenceWait)
            cadenceWait = healthy && w.atCadence(fps) ? cadenceWait - 1 : 2;
        if (cooldown) { --cooldown; return current; }
        if (w.received < 5 && !w.lost) {
            stable = unstable = 0;
            return current;
        }
        const auto total = double(w.received) + w.lost;
        const bool severe = w.lost >= 3 && w.lost / total >= .05;
        if (severe || w.poor || w.overloaded(fps) || (w.lost && w.lost / total >= .015)) {
            stable = 0;
            ++unstable;
            if (severe || unstable >= 2) {
                unstable = 0;
                cooldown = mode == AbrMode::LowLatency ? 1 : 2;
                reduced = true;
                return std::min(current, std::max(range.minimum, int(current * (severe ? 70LL : 90LL) / 100)));
            }
        } else {
            unstable = 0;
            const int ceiling = cadenceWait ? std::min(range.base, range.maximum) : range.maximum;
            if (current >= ceiling || !healthy) stable = 0;
            else if (++stable >= (mode == AbrMode::Quality ? 3u : 5u)) {
                stable = 0;
                int step = current / (reduced ? 50 : 20);
                reduced = false;
                return current + std::min(step, ceiling - current);
            }
        }
        return current;
    }
};
}
