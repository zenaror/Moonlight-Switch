// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "streaming_view.hpp"
#include "views/option_help.hpp"
#include "ingame_overlay_view.hpp"
#include "InputManager.hpp"
#include "streaming_input_overlay.hpp"
#include "Headset.hpp"
#include "../streaming/switch/StreamPreferences.hpp"
#include "../foundation/Touchpad.h"
#include "PerformanceLine.hpp"
#include "AVFrameHolder.hpp"
#include "../foundation/FrameBytes.h"
#include "../foundation/Microphone.h"
#include "../foundation/FoundationFec.h"
#include <Limelight.h>
#include <algorithm>
#include <cmath>

using namespace brls;

static const std::array<std::string, 7>& actionNames() {
    static const std::array<std::string, 7> names{
        "vplus/panel"_i18n, "vplus/mouse"_i18n, "vplus/keyboard"_i18n,
        "vplus/gyro"_i18n, "vplus/zoom"_i18n, "vplus/mute"_i18n, "hints/off"_i18n};
    return names;
}

StreamToolsTab::StreamToolsTab(StreamingView* stream, bool microphone, bool rates) {
    inflateFromXMLRes("xml/views/ingame_overlay/tools_tab.xml");
    auto valid = [weak = std::weak_ptr<int>(lifetime), generation = stream->controlGeneration] {
        auto* session = MoonlightSession::activeSession();
        return !weak.expired() && session && session->generation() == generation &&
               session->is_active() && !session->is_suspended();
    };
    auto selector = [this](const char* id) {
        return static_cast<SelectorCell*>(getView(id));
    };
    auto toggle = [this](const char* id) {
        return static_cast<BooleanCell*>(getView(id));
    };
    const auto& aim = stream->aim();
    selector("aim_mode")->init("vplus/aim_mode"_i18n,
        {"vplus/native"_i18n, "vplus/mouse"_i18n, "vplus/stick"_i18n}, int(aim.mode),
        [valid, stream](int index) {
            if (!valid()) return;
            auto value = stream->aim();
            value.mode = vplus::AimMode(index);
            stream->setAim(value);
            if (index) Application::notify("vplus/aim_help"_i18n);
        });
    selector("aim_horizontal")->init("vplus/aim_horizontal"_i18n,
        {"vplus/axis_z"_i18n, "vplus/axis_y"_i18n}, int(aim.horizontalAxis),
        [valid, stream](int index) {
            if (!valid()) return;
            auto value = stream->aim();
            value.horizontalAxis = vplus::HorizontalAxis(index);
            stream->setAim(value);
        });
    selector("aim_speed")->init("vplus/aim_speed"_i18n,
        {"50%", "75%", "100%", "125%", "150%", "175%", "200%"}, (aim.sensitivity - 50) / 25,
        [valid, stream](int index) {
            if (!valid()) return;
            auto value = stream->aim();
            value.sensitivity = 50 + 25 * index;
            stream->setAim(value);
        });
    auto inversion = [&](const char* id, const std::string& label, int flag) {
        toggle(id)->init(label, (aim.invert & flag) != 0, [valid, stream, flag](bool on) {
            if (!valid()) return;
            auto value = stream->aim();
            if (on) value.invert |= flag;
            else value.invert &= ~flag;
            stream->setAim(value);
        });
    };
    inversion("invert_x", "vplus/invert_x"_i18n, vplus::Aim::InvertX);
    inversion("invert_y", "vplus/invert_y"_i18n, vplus::Aim::InvertY);
#ifdef BOREALIS_USE_DEKO3D
    const auto& scales = switch_settings::zoomLevels;
    int current = 0;
    if (vplus::zoom().enabled()) {
        current = 1;
        for (int i = 2; i <= 4; ++i)
            if (std::abs(scales[i] - vplus::zoom().scale()) < std::abs(scales[current] - vplus::zoom().scale()))
                current = i;
    }
    selector("local_zoom")->init("vplus/zoom"_i18n,
        {"hints/off"_i18n, "vplus/zoom_touch"_i18n, "1.5×", "2×", "3×"}, current, [valid, stream](int index) {
            if (!valid() || index < 0 || size_t(index) >= std::size(switch_settings::zoomLevels)) return;
            auto& input = MoonlightInputManager::instance();
            if (!index && input.precision) return;
            if (index && input.precision) Application::notify("vplus/zoom_precision"_i18n);
            stream->setTouchMode(index);
            if (index) Application::notify("vplus/zoom_help"_i18n);
        });
#else
    selector("local_zoom")->removeFromSuperView(true);
#endif

    const auto& prefs = stream->tools();
    toggle("show_line")->init("vplus/line_enabled"_i18n,
        Settings::instance().stream_stats_mode() == StreamStatsMode::LINE,
        [valid, stream](bool enabled) { if (valid()) stream->setLineVisible(enabled); });
    selector("corner")->init("vplus/position"_i18n,
        {"vplus/tl"_i18n, "vplus/tr"_i18n, "vplus/bl"_i18n, "vplus/br"_i18n},
        prefs.corner, [valid, stream](int index) {
            if (!valid()) return;
            auto value = stream->tools();
            value.corner = index;
            stream->setTools(value);
        });
    auto metric = [&](const char* id, std::string label, unsigned flag) {
        toggle(id)->init(label, (prefs.metrics & flag) != 0, [valid, stream, flag](bool on) {
            if (!valid()) return;
            auto value = stream->tools();
            if (on) value.metrics |= flag;
            else value.metrics &= ~flag;
            stream->setTools(value);
        });
    };
    if (rates) metric("rates", "vplus/rates"_i18n, vplus::Rates);
    else toggle("rates")->removeFromSuperView(true);
    metric("received", "vplus/received"_i18n, vplus::Received);
    metric("low", "vplus/low"_i18n, vplus::Low);
    metric("host", "vplus/host"_i18n, vplus::Host);
    metric("network", "vplus/network"_i18n, vplus::Network);
    metric("decode", "vplus/decode"_i18n, vplus::Decode);

    auto* trigger = toggle("use_wheel");
    trigger->init("vplus/trigger"_i18n, prefs.wheel && !stream->wheelConflict(), [valid, trigger, stream](bool on) {
        if (!valid()) return;
        if (on && stream->wheelConflict()) {
            trigger->setOn(false, false);
            Application::notify("vplus/conflict"_i18n);
            return;
        }
        auto value = stream->tools();
        value.wheel = on;
        stream->setTools(value);
        if (on) Application::notify("vplus/wheel_help"_i18n);
    });
    std::vector<vplus::Action> choices;
    std::vector<std::string> names;
    for (size_t i = 0; i < actionNames().size(); ++i) {
        const auto action = vplus::Action(i);
        if (vplus::availableAction(action, microphone) != action) continue;
        choices.push_back(action);
        names.push_back(actionNames()[i]);
    }
    const char* ids[] = {"north", "east", "south", "west"};
    const std::string labels[] = {"vplus/north"_i18n, "vplus/east"_i18n,
                                  "vplus/south"_i18n, "vplus/west"_i18n};
    for (size_t i = 0; i < prefs.actions.size(); ++i) {
        const auto action = vplus::availableAction(prefs.actions[i], microphone);
        const auto selected = std::find(choices.begin(), choices.end(), action);
        selector(ids[i])->init(labels[i], names, int(selected - choices.begin()),
            [valid, stream, i, choices](int index) {
                if (!valid() || index < 0 || size_t(index) >= choices.size()) return;
                auto value = stream->tools();
                value.actions[i] = choices[index];
                stream->setTools(value);
            });
    }
    option_help::tools(*this);
}

bool StreamingView::wheelConflict() const {
    auto& settings = Settings::instance();
    for (const auto& combo : {settings.guide_key_options(), settings.overlay_options(),
                              settings.mouse_input_options(), settings.disconnect_options()}) {
        bool l = false, r = false, other = false;
        for (auto key : combo.buttons) {
            if (key == BUTTON_LSB) l = true;
            else if (key == BUTTON_RSB) r = true;
            else other = true;
        }
        if ((l && r) || ((l || r) && !other)) return true;
    }
    return false;
}

void StreamingView::refreshWheel() {
    auto& inputs = MoonlightInputManager::instance();
    inputs.wheelEnabled = preferences.wheel && !wheelConflict();
}

void StreamingView::cancelWheel() {
    auto& inputs = MoonlightInputManager::instance();
    wheel.cancel();
    if (inputs.wheelBusy) {
        inputs.wheelBusy = false;
        inputs.setInputEnabled(focused && !terminated);
    }
}

bool StreamingView::handleWheel() {
    auto& inputs = MoonlightInputManager::instance();
    if (!inputs.wheelEnabled || !focused || tempInputLock || keyboard || !session->is_active()) {
        if (wheel.blocking()) cancelWheel();
        return false;
    }
    auto* device = Application::getPlatform()->getInputManager();
    if (!device->getControllersConnectedCount()) {
        cancelWheel();
        return false;
    }
    ControllerState pad{};
    device->updateControllerState(&pad, 0);
    float x = pad.axes[RIGHT_X], y = pad.axes[RIGHT_Y];
    if (std::max(std::abs(pad.axes[LEFT_X]), std::abs(pad.axes[LEFT_Y])) >
        std::max(std::abs(x), std::abs(y))) {
        x = pad.axes[LEFT_X]; y = pad.axes[LEFT_Y];
    }
    if (pad.buttons[BUTTON_UP]) y = -1;
    if (pad.buttons[BUTTON_DOWN]) y = 1;
    if (pad.buttons[BUTTON_LEFT]) x = -1;
    if (pad.buttons[BUTTON_RIGHT]) x = 1;

    const bool wasBlocking = wheel.blocking();
    const int slot = wheel.update(pad.buttons[BUTTON_LSB], pad.buttons[BUTTON_RSB], x, y,
                                  pad.buttons[BUTTON_B], std::chrono::steady_clock::now());
    if (wheel.blocking()) {
        if (!wasBlocking) {
            inputs.wheelBusy = true;
            inputs.setInputEnabled(false);
        }
        inputs.dropInput();
        return true;
    }
    if (!wasBlocking) return false;
    inputs.wheelBusy = false;
    inputs.setInputEnabled(true);
    if (slot >= 0) runAction(vplus::availableAction(preferences.actions[size_t(slot)], foundationMicAvailable()));
    return true;
}

void StreamingView::runAction(vplus::Action action) {
    switch (action) {
    case vplus::Action::Panel:
        setLineVisible(Settings::instance().stream_stats_mode() == StreamStatsMode::OFF);
        break;
    case vplus::Action::Mouse:
        Application::pushActivity(new Activity(new StreamingInputOverlay(this)));
        break;
    case vplus::Action::Keyboard:
        addKeyboard();
        break;
    case vplus::Action::Aim: {
        auto value = aim();
        value.mode = vplus::AimMode((int(value.mode) + 1) % 3);
        setAim(value);
        const std::string mode = value.mode == vplus::AimMode::Native ? "vplus/native"_i18n :
            value.mode == vplus::AimMode::Mouse ? "vplus/mouse"_i18n : "vplus/stick"_i18n;
        Application::notify("vplus/gyro"_i18n + " · " + mode);
        break;
    }
    case vplus::Action::Zoom:
        setTouchMode(vplus::zoom().enabled() ? 0 : 3);
        Application::notify(vplus::zoom().enabled() ? "vplus/zoom_help"_i18n : "vplus/zoom_off"_i18n);
        break;
    case vplus::Action::Mute:
        if (headset::state() == headset::Live) {
            headset::select(headset::Muted);
            Application::notify("vplus/muted"_i18n);
        } else Application::notify("vplus/inactive"_i18n);
        break;
    case vplus::Action::None:
        break;
    }
}

void StreamingView::drawWheel(NVGcontext* vg, float width, float height) {
    const float centerX = width / 2, centerY = height / 2;
    constexpr float quarter = 1.57079633f;
    nvgSave(vg);
    nvgBeginPath(vg);
    nvgCircle(vg, centerX, centerY, 185);
    nvgFillColor(vg, nvgRGBA(5, 15, 24, 218));
    nvgFill(vg);
    nvgFontFaceId(vg, Application::getFont(FONT_REGULAR));
    nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
    nvgFontBlur(vg, 0);
    for (int i = 0; i < 4; ++i) {
        const float angle = (i - 1) * quarter;
        const bool selected = i == wheel.selected();
        nvgBeginPath(vg);
        nvgArc(vg, centerX, centerY, 177, angle - .77f, angle + .77f, NVG_CW);
        nvgArc(vg, centerX, centerY, 71, angle + .75f, angle - .75f, NVG_CCW);
        nvgClosePath(vg);
        nvgFillColor(vg, selected ? nvgRGB(87, 236, 206) : nvgRGB(38, 56, 72));
        nvgFill(vg);
        const auto action = vplus::availableAction(preferences.actions[i], foundationMicAvailable());
        const auto& label = actionNames()[size_t(action)];
        nvgFontSize(vg, 18);
        const float w = nvgTextBounds(vg, 0, 0, label.c_str(), nullptr, nullptr);
        if (w > 96) nvgFontSize(vg, 18 * 96 / w);
        nvgFillColor(vg, selected ? nvgRGB(5, 20, 31) : nvgRGB(242, 249, 249));
        nvgText(vg, centerX + 123 * std::cos(angle), centerY + 123 * std::sin(angle), label.c_str(), nullptr);
    }
    nvgFontSize(vg, 19);
    nvgFillColor(vg, nvgRGB(255, 255, 255));
    nvgText(vg, centerX, centerY - 12, "L3 + R3", nullptr);
    nvgFontSize(vg, 15);
    nvgFillColor(vg, nvgRGB(87, 236, 206));
    const auto hint = wheel.centering() ? "vplus/center"_i18n :
        wheel.selected() < 0 ? "common/cancel"_i18n : "vplus/release"_i18n;
    nvgText(vg, centerX, centerY + 13, hint.c_str(), nullptr);
    nvgRestore(vg);
}

void StreamingView::restoreTouchMode() {
    const bool pad = !foundationHost.empty() && (LiGetHostFeatureFlags() & FOUNDATION_PAD_FRAMES) != 0;
    const int mode = switch_settings::hostTouch(Settings::instance().host_options(host), pad);
    auto& input = MoonlightInputManager::instance();
    input.releasePad();
    input.precision = mode == switch_settings::precisionPad;
    input.setZoom(mode > 0 ? switch_settings::zoomLevels[mode] : 0);
}

void StreamingView::setTouchMode(int mode) {
    using namespace switch_settings;
    if (!HostOptions::accepts(Option::TouchMode, mode)) return;
    if (mode == precisionPad && (foundationHost.empty() || !(LiGetHostFeatureFlags() & FOUNDATION_PAD_FRAMES))) return;
    auto& input = MoonlightInputManager::instance();
    input.releasePad();
    input.precision = mode == precisionPad;
    input.setZoom(mode > 0 ? zoomLevels[mode] : 0);
    saveOption(Option::TouchMode, mode);
}

void StreamingView::setGain(int db) {
    if (foundationHost.empty() || !switch_settings::HostOptions::accepts(switch_settings::Option::Gain, db)) return;
    headset::setGainDb(db);
    saveOption(switch_settings::Option::Gain, db);
}

void StreamingView::reloadHostTools() {
    const auto options = Settings::instance().host_options(host);
    motion = switch_settings::hostAim(options, legacyAim);
    preferences = switch_settings::hostTools(options, game::profiles().tools());
    MoonlightInputManager::instance().setAim(motion);
    headset::setGainDb(foundationHost.empty() ? 0 : options[switch_settings::Option::Gain].value_or(0));
    if (session->is_active()) restoreTouchMode();
    refreshWheel();
    statsText.clear();
}

void StreamingView::setAim(const vplus::Aim& value) {
    if (!value.valid()) return;
    auto& settings = Settings::instance();
    auto options = settings.host_options(host);
    switch_settings::editAim(options, motion, value);
    motion = value;
    MoonlightInputManager::instance().setAim(motion);
    settings.save_stream_options(host, options);
}

void StreamingView::setTools(const vplus::Preferences& value) {
    if (!value.valid()) return;
    auto& settings = Settings::instance();
    auto options = settings.host_options(host);
    switch_settings::editTools(options, preferences, value);
    preferences = value;
    refreshWheel();
    settings.save_stream_options(host, options);
    statsText.clear();
}

void StreamingView::setLineVisible(bool visible) {
    Settings::instance().set_stream_stats_mode(visible ? StreamStatsMode::LINE : StreamStatsMode::OFF);
    Settings::instance().save();
    statsText.clear();
}

void StreamingView::drawLine(NVGcontext* vg, float width, float height) {
    nvgSave(vg);
    nvgFontFaceId(vg, Application::getFont(FONT_REGULAR));
    nvgFontSize(vg, 19);
    nvgFontBlur(vg, 0);
    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
    const auto now = std::chrono::steady_clock::now();
    if (statsText.empty() || now - statsTextTime >= std::chrono::milliseconds(250)) {
        vplus::PerformanceLine info;
        const auto us = LiGetMicroseconds();
        const auto& decode = session->session_stats()->video_decode_stats;
        const auto counter = AVFrameHolder::instance().getFrameCounter();
        if (counter.second) info.shown = counter.presented;
        if (preferences.metrics & vplus::Low) info.low = AVFrameHolder::instance().onePercentLow(now);
        const int target = abr.target ? abr.target : session->requested_config().bitrate;
        if (target > 0) info.target = target / 1000.;
        if ((preferences.metrics & vplus::Rates) && foundationFecActive()) {
            const int kbps = foundationFrameKbps(us);
            if (kbps >= 0) info.video = kbps / 1000.;
        }
        if (decode.recent(us / 1000)) {
            info.received = decode.current_received_fps;
            info.decode = decode.current_decoding_time;
            info.host = session->decoderInput.hostMs(us);
            uint32_t rtt, variance;
            if ((preferences.metrics & vplus::Network) && LiGetEstimatedRttInfo(&rtt, &variance))
                info.rtt = rtt;
        }
        const unsigned visible = foundationFecActive() ? preferences.metrics : preferences.metrics & ~vplus::Rates;
        statsText = info.format(visible, "vplus/target"_i18n, "vplus/video"_i18n);
        statsTextTime = now;
        statsBounds[0] = nvgTextBounds(vg, 0, 0, statsText.c_str(), nullptr, nullptr);
    }
    const bool bottom = (preferences.corner & 2) != 0;
    const float edge = width - 14 - (!bottom && headset::state() == headset::Live ? 146 : 0);
    const float available = std::max(1.f, edge - 40.f);
    const float scale = std::min(1.f, available / std::max(1.f, statsBounds[0]));
    const float span = statsBounds[0] * scale + 24;
    const float x = (preferences.corner & 1) ? edge - span : 14;
    const float y = bottom ? height - (session->connection_status_is_poor() ? 88 : 46) : 12;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, span, 32, 7);
    nvgFillColor(vg, nvgRGBA(7, 16, 26, 223));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + 4, y + 7, 3, 18, 1);
    nvgFillColor(vg, nvgRGB(78, 223, 198));
    nvgFill(vg);
    nvgFontSize(vg, 19 * scale);
    nvgFillColor(vg, nvgRGB(243, 249, 252));
    nvgText(vg, x + 14, y + 16, statsText.c_str(), nullptr);
    nvgRestore(vg);
}
#endif
