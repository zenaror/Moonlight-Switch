// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace switch_video {
// Move to the next half-Mbps boundary in the requested direction. A value
// already on the grid moves exactly one slot, also at a non-native preset.
inline int stepKbps(int current, bool right) {
    current = std::clamp(current, 500, 100000);
    const int slot = right ? current / 500 + 1 : (current - 1) / 500;
    return std::clamp(slot * 500, 500, 100000);
}

struct Mode {
    int width = 0, height = 0, fps = 0;

    bool operator==(const Mode& other) const {
        return width == other.width && height == other.height && fps == other.fps;
    }

    // Match the even dimensions sent by the Switch 1 client. A Native
    // selection follows the actual display, including its scale.
    static Mode resolve(int lines, int scale, int fps, int screenWidth, int screenHeight) {
        if (lines == -1) {
            if (screenWidth <= 0 || screenHeight <= 0 || screenWidth > 1920 || screenHeight > 1080 ||
                (scale != 50 && scale != 75 && scale != 100 && scale != 200)) return {};
            const int w = (screenWidth * scale + 50) / 100;
            const int h = (screenHeight * scale + 50) / 100;
            return {w + (w & 1), h + (h & 1), fps};
        }
        if (lines <= 0 || lines > 1440) return {};
        const int w = lines * 16 / 9;
        return {w + (w & 1), lines + (lines & 1), fps};
    }

    // Moonlight Qt and V+ Android interpolate the 30 FPS rate by pixel
    // count, then round once to whole Mbps. Cap only our suggestion.
    int recommendedKbps() const {
        if (width <= 0 || width > 3840 || height <= 0 || height > 2160 ||
            (fps != 30 && fps != 40 && fps != 60 && fps != 120)) return 0;
        struct Point { int pixels, mbps; };
        constexpr Point curve[] = {{640 * 360, 1}, {854 * 480, 2},
                                   {1280 * 720, 5}, {1920 * 1080, 10},
                                   {2560 * 1440, 20}, {3840 * 2160, 40}};
        const int pixels = width * height;
        const double factor = fps <= 60 ? fps / 30.0 : 2.0 * std::sqrt(fps / 60.0);
        Point low{0, 1};
        for (const auto& high : curve) {
            if (pixels <= high.pixels) {
                const double weight = double(pixels - low.pixels) / (high.pixels - low.pixels);
                const double base = low.mbps + weight * (high.mbps - low.mbps);
                return std::min(20L, std::lround(base * factor)) * 1000;
            }
            low = high;
        }
        return 0;
    }
};

// A reconnect with the same settings must keep a manual adjustment. An
// enabled ABR controller owns its base, as does a one-time network choice.
struct SessionPreset {
    Mode previous;
    bool temporary = false;
    int hostLimit = 0;

    int select(Mode next, int current, bool enabled, bool adaptive) {
        const bool changed = previous.width > 0 && previous.height > 0 && !(previous == next);
        if (next.width > 0 && next.height > 0) previous = next;
        if (!changed || !enabled || adaptive || temporary) return current;
        const int value = next.recommendedKbps();
        if (!value || (hostLimit > 0 && hostLimit < 500)) return current;
        return hostLimit > 0 ? std::min(value, hostLimit) : value;
    }
};
}
