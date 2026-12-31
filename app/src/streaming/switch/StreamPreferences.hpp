// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../switch/HostOptions.hpp"
#include "BitratePreset.hpp"
#include "GameProfiles.hpp"

namespace switch_settings {
inline constexpr float zoomLevels[] = {0, 1, 1.5f, 2, 3};
inline constexpr int precisionPad = -1;
inline constexpr Option wheelSlots[] = {Option::North, Option::East, Option::South, Option::West};

// Take legacy values as defaults without migrating any game or modifying
// another host when a tab opens. Only explicit edits create overrides.
inline vplus::Aim hostAim(const HostOptions& options, vplus::Aim value) {
    value.mode = vplus::AimMode(options[Option::AimMode].value_or(int(value.mode)));
    value.horizontalAxis = vplus::HorizontalAxis(options[Option::Axis].value_or(int(value.horizontalAxis)));
    value.sensitivity = options[Option::Sensitivity].value_or(value.sensitivity);
    const bool x = options[Option::InvertX].value_or(value.invert & vplus::Aim::InvertX);
    const bool y = options[Option::InvertY].value_or(value.invert & vplus::Aim::InvertY);
    value.invert = (x ? vplus::Aim::InvertX : 0) | (y ? vplus::Aim::InvertY : 0);
    return value;
}

inline void editAim(HostOptions& options, const vplus::Aim& before, const vplus::Aim& value) {
    if (before.mode != value.mode) options[Option::AimMode] = int(value.mode);
    if (before.horizontalAxis != value.horizontalAxis) options[Option::Axis] = int(value.horizontalAxis);
    if (before.sensitivity != value.sensitivity) options[Option::Sensitivity] = value.sensitivity;
    const int changed = before.invert ^ value.invert;
    if (changed & vplus::Aim::InvertX) options[Option::InvertX] = bool(value.invert & vplus::Aim::InvertX);
    if (changed & vplus::Aim::InvertY) options[Option::InvertY] = bool(value.invert & vplus::Aim::InvertY);
}

inline vplus::Preferences hostTools(const HostOptions& options, vplus::Preferences value) {
    value.corner = options[Option::Corner].value_or(value.corner);
    value.metrics = options[Option::Metrics].value_or(value.metrics);
    value.wheel = options[Option::Wheel].value_or(value.wheel);
    for (size_t i = 0; i < value.actions.size(); ++i)
        value.actions[i] = vplus::Action(options[wheelSlots[i]].value_or(int(value.actions[i])));
    return value;
}

inline void editTools(HostOptions& options, const vplus::Preferences& before, const vplus::Preferences& value) {
    if (before.corner != value.corner) options[Option::Corner] = value.corner;
    if (before.metrics != value.metrics) options[Option::Metrics] = int(value.metrics);
    if (before.wheel != value.wheel) options[Option::Wheel] = value.wheel;
    for (size_t i = 0; i < value.actions.size(); ++i)
        if (before.actions[i] != value.actions[i]) options[wheelSlots[i]] = int(value.actions[i]);
}

// The overlay stores one mutually exclusive touch choice. Never revive
// contacts, gesture positions, or a previous connection's negotiated flags.
inline int hostTouch(const HostOptions& options, bool padAvailable) {
    const int value = options[Option::TouchMode].value_or(0);
    if (value == precisionPad && !padAvailable) return 0;
    return HostOptions::accepts(Option::TouchMode, value) ? value : 0;
}

// Used by the network prompt, the ZR preview and the actual launch. Keep
// the underlying global/game profile available for Restore and rollback.
inline game::Profile hostVideo(const HostOptions& options, game::Profile value,
                               int nativeHeight, int hostLimit) {
    if (!value.valid()) return value;
    const int originalHeight = value.displayHeight(nativeHeight);
    const int originalFps = value.fps;
    value.height = options[Option::Height].value_or(value.height);
    value.fps = options[Option::Fps].value_or(value.fps);
    value.automaticFec = options[Option::Fec].value_or(value.automaticFec);
    if (options[Option::Bitrate]) {
        value.kbps = *options[Option::Bitrate];
    } else if (value.mode == foundation::AbrMode::Off &&
               (originalHeight != value.displayHeight(nativeHeight) || originalFps != value.fps)) {
        const auto mode = switch_video::Mode::resolve(value.height, value.scale, value.fps,
                                                       nativeHeight * 16 / 9, nativeHeight);
        if (const int recommended = mode.recommendedKbps()) value.kbps = recommended;
    }
    if (hostLimit >= 500) value.kbps = std::min(value.kbps, hostLimit);
    return value;
}
}
