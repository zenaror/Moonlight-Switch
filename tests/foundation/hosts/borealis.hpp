// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

namespace brls {
enum ControllerButton {
    BUTTON_LT, BUTTON_LB, BUTTON_LSB, BUTTON_UP, BUTTON_RIGHT, BUTTON_DOWN, BUTTON_LEFT,
    BUTTON_BACK, BUTTON_GUIDE, BUTTON_START, BUTTON_RSB, BUTTON_Y, BUTTON_B, BUTTON_A,
    BUTTON_X, BUTTON_RB, BUTTON_RT
};
namespace literals {
inline std::string operator""_i18n(const char* text, size_t) { return text; }
}
struct Application {
    static constexpr int windowWidth = 1280, windowHeight = 720;
    static void notify(std::string) {}
    static std::vector<int> getActivitiesStack() { return {}; }
};
struct Logger {
    static void warning(const char*) {}
};
}
