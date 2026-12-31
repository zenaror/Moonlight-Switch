// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <climits>
#include <cstddef>
#include <optional>

struct json_t;

namespace switch_settings {
// Sparse by design. An absent value follows the current global setting,
// even when the global changes after this host was paired.
enum class Option {
    Layout, Keyboard, Fingers, Touch, GuideButtons, GuideSystem,
    Volume, Rumble, Stick, MouseSpeed, Scroll, Dithering, DitheringStrength,
    Upscaling, Rcas, RcasStrength, Stats, Log,
    Bitrate, Fec, Fps, Height, Gain, TouchMode,
    AimMode, Axis, Sensitivity, InvertX, InvertY, Corner, Metrics, Wheel,
    North, East, South, West, Count
};

struct HostOptions {
    struct Spec {
        const char* key;
        int min, max;
    };

    static constexpr Spec specs[] = {
        {"current_mapping_layout", 0, INT_MAX},
        {"keyboard_type", 0, 1},
        {"keyboard_fingers", -1, 5},
        {"touchscreen_mouse_mode", 0, 1},
        {"guide_buttons_mask", 0, 131071},
        {"guide_system_button", 0, 2},
        {"stream_volume", 0, 500},
        {"rumble_force", 0, 100},
        {"swap_joycon_stick_to_dpad", 0, 1},
        {"mouse_speed_multiplier", 0, 100},
        {"mouse_scroll_multiplier", 10, 200},
        {"enable_dithering", 0, 1},
        {"dithering_strength", 1, 10},
        {"upscaling_mode", 0, 2},
        {"enable_rcas", 0, 1},
        {"rcas_strength", 0, 100},
        {"stream_stats", 0, 3},
        {"write_log", 0, 1},
        {"bitrate_kbps", 500, 100000},
        {"automatic_fec", 0, 1},
        {"fps", 30, 60},
        {"height", 720, 1080},
        {"trrs_gain_db", -20, 20},
        {"touch_mode", -1, 4}, // -1 precision pad, 0 off, 1..4 local zoom
        {"aim_mode", 0, 2},
        {"aim_horizontal", 0, 1},
        {"aim_speed", 50, 200},
        {"invert_x", 0, 1},
        {"invert_y", 0, 1},
        {"line_corner", 0, 3},
        {"line_metrics", 0, 63},
        {"wheel_enabled", 0, 1},
        {"wheel_north", 0, 6},
        {"wheel_east", 0, 6},
        {"wheel_south", 0, 6},
        {"wheel_west", 0, 6},
    };
    static constexpr std::size_t count = static_cast<std::size_t>(Option::Count);
    static_assert(sizeof(specs) / sizeof(Spec) == count);
    static constexpr int gainLevels[] = {-20, -15, -10, -6, -3, 0, 3, 6, 10, 15, 20};

    static bool accepts(Option key, long long value) {
        const auto i = static_cast<std::size_t>(key);
        if (i >= count || value < specs[i].min || value > specs[i].max) return false;
        switch (key) {
        case Option::Fingers: return value == -1 || value >= 3;
        case Option::Upscaling: return value != 1; // MetalFX
        case Option::Fps: return value == 30 || value == 60;
        case Option::Height: return value == 720 || value == 1080;
        case Option::Sensitivity: return value % 25 == 0;
        case Option::Gain:
            for (int db : gainLevels) if (db == value) return true;
            return false;
        default: return true;
        }
    }

    std::array<std::optional<int>, count> values{};
    std::optional<int>& operator[](Option key) { return values[static_cast<std::size_t>(key)]; }
    const std::optional<int>& operator[](Option key) const { return values[static_cast<std::size_t>(key)]; }

    void load(const json_t* host);
    bool save(json_t* host) const;
};
}
