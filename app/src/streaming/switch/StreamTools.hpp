// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

namespace vplus {
enum class AimMode { Native, Mouse, Stick };
enum class HorizontalAxis { Z, Y };
struct Aim {
    static constexpr int InvertX = 1, InvertY = 2;
    AimMode mode = AimMode::Native;
    int sensitivity = 100;
    int invert = 0; // simulated output, independent of the selected sensor axis
    HorizontalAxis horizontalAxis = HorizontalAxis::Z;

    bool valid() const {
        return mode >= AimMode::Native && mode <= AimMode::Stick &&
               sensitivity >= 50 && sensitivity <= 200 && sensitivity % 25 == 0 &&
               invert >= 0 && invert <= 3 &&
               (horizontalAxis == HorizontalAxis::Z || horizontalAxis == HorizontalAxis::Y);
    }
};

enum class Action { Panel, Mouse, Keyboard, Aim, Zoom, Mute, None };

// A global shortcut can refer to a capability missing from this session.
// Hide it locally without changing the saved choice for another PC.
inline Action availableAction(Action action, bool microphone) {
    return action == Action::Mute && !microphone ? Action::None : action;
}
enum Metric : unsigned { Rates = 1, Received = 2, Low = 4, Host = 8, Network = 16, Decode = 32 };
constexpr unsigned allMetrics = Rates | Received | Low | Host | Network | Decode;

struct Preferences {
    int corner = 0; // TL, TR, BL, BR
    unsigned metrics = allMetrics;
    bool wheel = false;
    // Clockwise, starting at the top. No action can enable the microphone,
    // start a host command, or terminate the remote application.
    std::array<Action, 4> actions{Action::Panel, Action::Mouse, Action::Keyboard, Action::Aim};

    bool valid() const {
        if (corner < 0 || corner > 3 || (metrics & ~allMetrics)) return false;
        for (const auto item : actions)
            if (item < Action::Panel || item > Action::None) return false;
        return true;
    }
};
}
