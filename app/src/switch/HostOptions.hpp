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
    Upscaling, Rcas, RcasStrength, Stats, Log, Count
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
    };
    static constexpr std::size_t count = static_cast<std::size_t>(Option::Count);
    static_assert(sizeof(specs) / sizeof(Spec) == count);

    std::array<std::optional<int>, count> values{};
    std::optional<int>& operator[](Option key) { return values[static_cast<std::size_t>(key)]; }
    const std::optional<int>& operator[](Option key) const { return values[static_cast<std::size_t>(key)]; }

    void load(const json_t* host);
    bool save(json_t* host) const;
};
}
