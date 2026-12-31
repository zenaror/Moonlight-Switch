//
//  ingame_overlay.cpp
//  Moonlight
//
//  Created by Даниил Виноградов on 29.05.2021.
//

#ifdef PLATFORM_SWITCH
#include <borealis/platforms/switch/switch_input.hpp>
#endif

#include "helper.hpp"
#include "MouseScrollSettings.hpp"
#include "SystemButtonSettings.hpp"
#include "ingame_overlay_view.hpp"
#include "streaming_input_overlay.hpp"
#include "button_selecting_dialog.hpp"
#include "UpscalingSupport.hpp"

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "foundation/FoundationFec.h"
#include "bitrate_dialog.hpp"
#include "views/host_layout_cell.hpp"
#include "views/option_help.hpp"
#include "foundation/Microphone.h"
#include "foundation/Touchpad.h"
#include "InputManager.hpp"
#include "streaming/switch/Headset.hpp"
#include "streaming/switch/StreamPreferences.hpp"
#endif
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

#define SET_SETTING(n, func)                                                   \
    case n:                                                                    \
        Settings::instance().func;                                             \
        break;

#define GET_SETTINGS(combo_box, n, i)                                          \
    case n:                                                                    \
        combo_box->setSelection(i);                                            \
        break;

#define DEFAULT                                                                \
    default:                                                                   \
        break;

using namespace brls;

namespace {
void updateStrengthControl(BooleanSliderCell* cell,
                           bool enabled, const std::string& detailText) {
    cell->setSliderVisibility(enabled ? brls::Visibility::VISIBLE
                                      : brls::Visibility::GONE);
    cell->setValueText(enabled ? detailText : "");
}

float sliderProgressToDitheringStrength(float progress) {
    return static_cast<float>(int(progress * 9.0f + 0.5f) + 1);
}

float ditheringStrengthToSliderProgress(float strength) {
    if (strength < 1.0f)
        strength = 1.0f;
    else if (strength > 10.0f)
        strength = 10.0f;

    return (strength - 1.0f) / 9.0f;
}

std::string getDitheringStrengthText(float strength) {
    return std::to_string(int(strength));
}

std::string getRcasStrengthText(float strength) {
    return std::to_string(int(strength * 100.0f)) + "%";
}
}

bool debug = false;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
namespace {
struct FoundationFeatures {
    bool bitrate, fec, microphone, touchpad, commands;

    bool any() const { return bitrate || fec || microphone || touchpad || commands; }
};

bool hasCurrentSession(uint64_t generation) {
    auto* session = MoonlightSession::activeSession();
    return session && session->generation() == generation &&
           session->is_active() && !session->is_suspended();
}

class FoundationTab final : public brls::Box {
  public:
    FoundationTab(StreamingView* streamView, FoundationFeatures features);

  private:
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
};

FoundationTab::FoundationTab(StreamingView* streamView, FoundationFeatures features) {
    this->inflateFromXMLRes("xml/views/ingame_overlay/foundation_tab.xml");

    // A network or decoder restart can replace the stream before the next
    // draw updates controlGeneration, or while a picker is fading out.
    auto sameSession = [generation = streamView->controlGeneration] {
        return hasCurrentSession(generation);
    };
    auto valid = [weak = std::weak_ptr<int>(lifetime), sameSession] {
        return !weak.expired() && sameSession();
    };
    // Closing the overlay can destroy this tab before the animation ends.
    // At that point only the session must still match.
    auto closeAndApply = [this, sameSession](auto apply) {
        this->dismiss([sameSession, apply] {
            if (sameSession()) apply();
        });
    };

    auto* adaptive = static_cast<brls::DetailCell*>(getView("adaptive_bitrate"));
    auto* bitrate = static_cast<brls::DetailCell*>(getView("runtime_bitrate"));
    auto* commands = static_cast<brls::DetailCell*>(getView("super_commands"));
    if (features.commands) {
        commands->setText("settings/super_commands"_i18n);
        commands->registerClickAction([valid, streamView](View*) {
            if (!valid()) return true;
            const auto list = streamView->getApp().commands;
            if (list.empty()) {
                Application::notify("settings/cmd_unavailable"_i18n);
                return true;
            }
            std::vector<std::string> labels;
            for (const auto& item : list) labels.push_back(item.label);
            auto* dropdown = new Dropdown("Super Commands", labels, [](int) {}, 0,
                [valid, list, streamView](int index) {
                    if (!valid() || index < 0 || size_t(index) >= list.size()) return;
                    auto* dialog = new Dialog("settings/cmd_confirm"_i18n + list[index].label + " [" + list[index].id + "]?");
                    dialog->addButton("common/cancel"_i18n, [] {});
                    dialog->addButton("settings/cmd_run"_i18n, [valid, streamView, command = list[index]] {
                        if (valid()) streamView->checkCommands(command);
                    });
                    dialog->open();
                });
            Application::pushActivity(new Activity(dropdown));
            return true;
        });
    } else commands->removeFromSuperView(true);
    auto* pad = static_cast<brls::BooleanCell*>(getView("precision_pad"));
    if (features.touchpad) {
        pad->init("settings/precision_pad"_i18n, MoonlightInputManager::instance().precision, [valid, streamView](bool enabled) {
            if (valid()) streamView->setTouchMode(enabled ? switch_settings::precisionPad : 0);
        });
    } else pad->removeFromSuperView(true);
    auto* mic = static_cast<brls::SelectorCell*>(getView("runtime_mic"));
    if (features.microphone) {
        const bool ready = foundationMicReady();
        std::vector<std::string> modes{"settings/mic_off"_i18n};
        if (ready) {
            modes.push_back("settings/mic_muted"_i18n);
            modes.push_back("settings/mic_live"_i18n);
        } else modes.push_back("settings/mic_prepare"_i18n);
        mic->init("settings/mic"_i18n, modes, ready ? int(headset::state()) : 0, [](int) {},
            [valid, closeAndApply, streamView, ready](int selected) {
                if (!valid()) return;
                if (!ready && selected == 1)
                    closeAndApply([streamView] { streamView->prepareHeadset(); });
                else if (ready && selected >= 0 && selected <= 2)
                    headset::select(static_cast<headset::State>(selected));
            });
    } else mic->removeFromSuperView(true);
    auto* gain = static_cast<brls::SelectorCell*>(getView("mic_gain"));
    if (features.microphone) {
        static constexpr auto& db = switch_settings::HostOptions::gainLevels;
        std::vector<std::string> values;
        int current = 5;
        for (int level : db) {
            if (level == headset::gainDb()) current = int(values.size());
            values.push_back((level > 0 ? "+" : "") + std::to_string(level) + " dB");
        }
        gain->init("vplus/gain"_i18n, values, current, [valid, streamView](int selected) {
            if (valid() && selected >= 0 && size_t(selected) < std::size(db))
                streamView->setGain(db[selected]);
        });
    } else gain->removeFromSuperView(true);
    auto* fec = static_cast<brls::SelectorCell*>(getView("runtime_fec"));
    if (features.fec) {
        std::vector<std::string> modes{"settings/fec_host"_i18n, "settings/fec_auto"_i18n};
        fec->init("settings/fec_request"_i18n, modes, streamView->automaticFec() ? 1 : 0, [](int) {},
            [valid, closeAndApply, streamView](int selected) {
                if (!valid() || selected < 0 || selected > 1) return;
                const bool automatic = selected == 1;
                if (streamView->automaticFec() != automatic)
                    closeAndApply([streamView, automatic] { streamView->reconnectFec(automatic); });
                else streamView->reconnectFec(automatic);
            });
    } else fec->removeFromSuperView(true);
    auto* fps = static_cast<brls::SelectorCell*>(getView("runtime_fps"));
    auto* resolution = static_cast<brls::SelectorCell*>(getView("runtime_resolution"));
    auto* restore = static_cast<brls::DetailCell*>(getView("restore_profile"));
    // Restrict controls to Foundation sessions with modern control negotiation.
    if (features.bitrate && features.fec) {
        // Keep custom startup modes visible without treating them as presets.
        const int rate = streamView->activeFps(), lines = streamView->activeHeight();
        std::vector<std::string> rates{"30", "60"}, sizes{"720p", "1080p"};
        if (rate != 30 && rate != 60) rates.push_back(std::to_string(rate));
        if (lines != 720 && lines != 1080) sizes.push_back(std::to_string(lines) + "p");
        fps->init("settings/fps_request"_i18n, rates, rate == 30 ? 0 : rate == 60 ? 1 : 2, [](int) {},
            [valid, closeAndApply, streamView](int selected) {
                if (!valid() || selected < 0 || selected > 1) return;
                const int value = selected == 0 ? 30 : 60;
                if (streamView->activeFps() != value)
                    closeAndApply([streamView, value] { streamView->reconnectProfile(0, value); });
                else streamView->reconnectProfile(0, value);
            });
        resolution->init("settings/res_request"_i18n, sizes,
            lines == 720 ? 0 : lines == 1080 ? 1 : 2, [](int) {}, [valid, closeAndApply, streamView](int selected) {
                if (!valid() || selected < 0 || selected > 1) return;
                const int height = selected == 0 ? 720 : 1080;
                if (streamView->activeHeight() != height)
                    closeAndApply([streamView, height] { streamView->reconnectProfile(height, 0); });
                else streamView->reconnectProfile(height, 0);
            });
        if (streamView->canRestoreProfile()) {
            restore->setText("settings/restore_profile"_i18n);
            restore->registerClickAction([valid, closeAndApply, streamView](View*) {
                if (valid()) closeAndApply([streamView] { streamView->reconnectProfile(0, 0); });
                return true;
            });
        } else restore->removeFromSuperView(true);
    } else {
        fps->removeFromSuperView(true);
        resolution->removeFromSuperView(true);
        restore->removeFromSuperView(true);
    }
    if (features.bitrate) {
        using foundation::AbrMode;
        const std::vector<std::string> names{"settings/abr_off"_i18n, "settings/abr_balanced"_i18n,
            "settings/abr_quality"_i18n, "settings/abr_latency"_i18n};
        // An automatic restore can finish after this tab opened. Refresh the
        // current tab, even if the original picker is already gone.
        streamView->refreshBitrate = [valid, streamView, names, adaptive, bitrate] {
            if (!valid()) return;
            const auto& state = streamView->bitrateState();
            adaptive->setDetailText(names[int(state.mode)]);
            bitrate->setText(state.mode == AbrMode::Off ? "settings/bitrate_target"_i18n :
                                                        "settings/abr_base"_i18n);
            bitrate->setDetailText(fmt::format("{:.1f} Mbps", state.base / 1000.));
        };
        adaptive->setText("settings/abr"_i18n);
        streamView->refreshBitrate();
        adaptive->registerClickAction([valid, streamView, names](View*) {
            if (!valid() || streamView->bitratePending) return true;
            const auto state = streamView->bitrateState();
            auto* picker = new Dropdown("settings/abr"_i18n, names, [](int) {}, int(state.mode),
                [valid, streamView](int choice) {
                    if (!valid() || choice < 0 || choice > int(AbrMode::LowLatency)) return;
                    streamView->selectAbrMode(AbrMode(choice));
                });
            Application::pushActivity(new Activity(picker));
            return true;
        });
        bitrate->registerClickAction([valid, streamView](View*) {
            if (!valid() || streamView->bitratePending) return true;
            const auto state = streamView->bitrateState();
            showBitrateDialog(state, Settings::instance().bitrate(), [valid, streamView](int value) {
                if (valid()) streamView->changeBitrateBase(value);
            });
            return true;
        });
    } else {
        bitrate->removeFromSuperView(true);
        adaptive->removeFromSuperView(true);
    }
    option_help::foundation(*this);
}
} // namespace
#endif

// MARK: - Ingame Overlay View
IngameOverlay::IngameOverlay(StreamingView* streamView)
    : streamView(streamView) {
    this->inflateFromXMLRes("xml/views/ingame_overlay/overlay.xml");
    auto* tabs = static_cast<brls::TabFrame*>(getView("stream_tabs"));

    // Scope the factories to this overlay, never to a global session pointer.
    tabs->addTab("streaming/options"_i18n, [streamView] { return new OptionsTab(streamView); });
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    auto controls = [streamView]() -> FoundationFeatures {
        if (!hasCurrentSession(streamView->controlGeneration)) return {};
        const auto data = GameStreamClient::instance().server_data(streamView->getHost());
        if (!data.foundationCandidate || !data.paired) return {};
        return {
            !data.bitrateClient.empty() && streamView->bitrateState().base >= 500,
            foundationFecActive(), foundationMicAvailable(),
            (LiGetHostFeatureFlags() & FOUNDATION_PAD_FRAMES) != 0,
            !streamView->getApp().commands.empty()};
    };
    if (controls().any()) {
        tabs->addTab("Foundation", [streamView, controls] {
            // TabFrame invokes the factory again when focus returns. Don't
            // reuse capabilities negotiated before a restart under the menu.
            const auto features = controls();
            return features.any() ? new FoundationTab(streamView, features) : nullptr;
        });
    }
    // Zoom, gyro and local timing remain useful with any GameStream host.
    tabs->addTab(controls().any() ? "Moonlight V+" : "vplus/local_tools"_i18n,
        [streamView, controls] {
            auto features = controls();
            return new StreamToolsTab(streamView, features.microphone, features.fec);
        });
#endif
    tabs->addTab("streaming/logout"_i18n, [streamView] { return new LogoutTab(streamView); });

    addGestureRecognizer(
        new TapGestureRecognizer([this](TapGestureStatus status, Sound* sound) {
            if (status.state == GestureState::END)
                this->dismiss();
        }));

    applet->addGestureRecognizer(new TapGestureRecognizer(
        [](TapGestureStatus status, Sound* sound) {}));

    getAppletFrameItem()->title =
        streamView->getHost().hostname + ": " + streamView->getApp().name;
    updateAppletFrameItem();
}

brls::AppletFrame* IngameOverlay::getAppletFrame() { return applet; }

// MARK: - Logout Tab
LogoutTab::LogoutTab(StreamingView* streamView) : streamView(streamView) {
    this->inflateFromXMLRes("xml/views/ingame_overlay/logout_tab.xml");

    disconnect->setText("streaming/disconnect"_i18n);
    disconnect->registerClickAction([this, streamView](View* view) {
        this->dismiss([streamView] { streamView->terminate(false); });
        return true;
    });

    terminateButton->setText("streaming/terminate"_i18n);
    terminateButton->registerClickAction([this, streamView](View* view) {
        this->dismiss([streamView] { streamView->terminate(true); });
        return true;
    });
}

// MARK: - Options Tab
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void OptionsTab::setupHostOptions() {
    using switch_settings::Option;
    const auto host = streamView->getHost();
    auto* list = inputOverlayButton->getParent();
    auto* title = new brls::Header();
    title->setTitle(brls::getStr("host/only_for", host.hostname));
    list->addView(title, 0);
    auto* layout = new HostLayoutCell(host, [weak = std::weak_ptr<int>(lifetime),
                                             generation = streamView->controlGeneration, host](int index) {
        if (weak.expired() || !hasCurrentSession(generation) ||
            !Settings::instance().set_host_layout(host, index)) return false;
        MoonlightInputManager::instance().reloadButtonMappingLayout();
        return true;
    });
    layout->setId("host_layout");
    list->addView(layout, 1);

    auto* reset = new brls::DetailCell();
    reset->setId("restore_global");
    reset->setText("host/restore"_i18n);
    reset->registerClickAction([this, host](View*) {
        const std::array<std::string, switch_settings::HostOptions::count> names{
            "host/layout"_i18n,
            "settings/keyboard_type"_i18n,
            "settings/keyboard_fingers"_i18n,
            "settings/touchscreen_mouse_mode"_i18n,
            "settings/guide_key_buttons"_i18n,
            "settings/use_system_button"_i18n,
            "streaming/volume"_i18n,
            "settings/rumble_force"_i18n,
            "settings/swap_stick_to_dpad"_i18n,
            "streaming/mouse_speed"_i18n,
            "settings/mouse_scroll_sensitivity"_i18n,
            "settings/dithering"_i18n,
            "host/dither_strength"_i18n,
            "settings/upscaling"_i18n,
            "settings/rcas_sharpening"_i18n,
            "host/rcas_strength"_i18n,
            "settings/stream_stats"_i18n,
            "streaming/show_logs"_i18n,
            "host/bitrate"_i18n,
            "host/fec"_i18n,
            "host/fps"_i18n,
            "host/resolution"_i18n,
            "vplus/gain"_i18n,
            "host/touch_mode"_i18n,
            "vplus/aim_mode"_i18n,
            "vplus/aim_horizontal"_i18n,
            "vplus/aim_speed"_i18n,
            "vplus/invert_x"_i18n,
            "vplus/invert_y"_i18n,
            "vplus/position"_i18n,
            "host/metrics"_i18n,
            "vplus/trigger"_i18n,
            "vplus/wheel"_i18n + " · " + "vplus/north"_i18n,
            "vplus/wheel"_i18n + " · " + "vplus/east"_i18n,
            "vplus/wheel"_i18n + " · " + "vplus/south"_i18n,
            "vplus/wheel"_i18n + " · " + "vplus/west"_i18n,
        };
        const auto options = Settings::instance().host_options(host);
        // B81 stored the adaptive mode with the paired profile identity.
        // Keep that file compatible, but offer one reset menu for all tabs.
        std::vector<std::optional<Option>> customized;
        std::vector<std::string> labels;
        for (size_t i = 0; i < names.size(); ++i) {
            if (!options.values[i]) continue;
            customized.push_back(Option(i));
            labels.push_back(names[i]);
        }
        if (streamView->hasHostAbr()) {
            customized.push_back(std::nullopt);
            labels.push_back("settings/abr"_i18n);
        }
        if (labels.empty()) {
            Application::notify("host/all_global"_i18n);
            return true;
        }
        if (labels.size() > 1) {
            customized.push_back(Option::Count);
            labels.push_back("host/restore_all"_i18n);
        }
        auto valid = [weak = std::weak_ptr<int>(lifetime), generation = streamView->controlGeneration] {
            return !weak.expired() && hasCurrentSession(generation);
        };
        auto* dropdown = new Dropdown("host/restore"_i18n, labels, [](int) {}, 0,
            [this, valid, host, labels, customized](int index) {
                if (!valid() || index < 0 || size_t(index) >= customized.size()) return;
                auto* confirm = new Dialog(brls::getStr("host/restore_message", labels[index], host.hostname));
                confirm->addButton("common/cancel"_i18n, [] {});
                confirm->addButton("host/restore_action"_i18n, [this, valid, host, which = customized[index]] {
                    if (!valid() || streamView->bitratePending) return;
                    if (which && !Settings::instance().reset_host_options(host, *which)) return;
                    if (which && *which >= Option::Gain) streamView->reloadHostTools();
                    if ((!which || *which == Option::Count) && !streamView->forgetHostAbr())
                        Application::notify("app_list/save_failed"_i18n);
                    MoonlightInputManager::instance().reloadButtonMappingLayout();
                    Application::enableDebuggingView(Settings::instance().write_log());
                    // Rebuild every dependent control from the effective values on next open.
                    dismiss();
                });
                confirm->open();
            });
        Application::pushActivity(new Activity(dropdown));
        return true;
    });
    list->addView(reset, 2);
}
#endif

OptionsTab::OptionsTab(StreamingView* streamView) : streamView(streamView) {
    this->inflateFromXMLRes("xml/views/ingame_overlay/options_tab.xml");
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    Settings::instance().initializing_options(true);
    setupHostOptions();
#endif

    guideKeyButtons->setText("settings/guide_key_buttons"_i18n);
    setupButtonsSelectorCell(guideKeyButtons,
                             Settings::instance().guide_key_options().buttons);
    guideKeyButtons->registerClickAction([this](View* view) {
        ButtonSelectingDialog* dialog = ButtonSelectingDialog::create(
            "settings/guide_key_setup_message"_i18n, [this](auto buttons) {
                auto options = Settings::instance().guide_key_options();
                options.buttons = buttons;
                Settings::instance().set_guide_key_options(options);
                setupButtonsSelectorCell(guideKeyButtons, buttons);
            });

        dialog->open();
        return true;
    });

#ifndef PLATFORM_SWITCH
    guideBySystemButton->removeFromSuperView();
#else
    guideBySystemButton->init(
        "settings/use_system_button"_i18n,
        systemButtonOptions(),
        (int) Settings::instance().get_guide_system_button(), [this](int value) {
            if (value != 0 && Settings::instance().get_overlay_system_button() == (ButtonOverrideType) value) {
                brls::sync([this, value](){
                    showError("settings/system_button_duplication_error"_i18n, [](){});
                });
                guideBySystemButton->setSelection((int) Settings::instance().get_guide_system_button(), true);
                return;
            }

            Settings::instance().set_guide_system_button((ButtonOverrideType) value);

            auto color = Settings::instance().get_guide_system_button() == ButtonOverrideType::NONE ?
                Application::getTheme()["brls/text_disabled"] : Application::getTheme()["brls/accent"];
            guideBySystemButton->setDetailTextColor(color);
        });
    auto color = Settings::instance().get_guide_system_button() == ButtonOverrideType::NONE ?
         Application::getTheme()["brls/text_disabled"] : Application::getTheme()["brls/accent"];
    guideBySystemButton->setDetailTextColor(color);
#endif

    volumeHeader->setSubtitle(
        std::to_string(Settings::instance().get_volume()) + "%");
    float amplification =
        Settings::instance().get_volume_amplification() ? 500.0f : 100.0f;
    float progress = (float) Settings::instance().get_volume() / amplification;
    volumeSlider->getProgressEvent()->subscribe(
        [this, amplification](float progress) {
            int volume = int(progress * amplification);
            Settings::instance().set_volume(volume);
            volumeHeader->setSubtitle(std::to_string(volume) + "%");
        });
    volumeSlider->setProgress(progress);

    float rumbleForceProgress = Settings::instance().get_rumble_force();
    rumbleForceSlider->getProgressEvent()->subscribe([this](float value) {
        std::stringstream stream;
        stream << std::fixed << std::setprecision(1) << int(value * 100);
        rumbleForceHeader->setSubtitle(stream.str() + "%");
        Settings::instance().set_rumble_force(value);
    });
    rumbleForceSlider->setProgress(rumbleForceProgress);

    float mouseProgress =
        ((float) Settings::instance().get_mouse_speed_multiplier() / 100.0f);
    mouseSlider->getProgressEvent()->subscribe([this](float value) {
        float multiplier = value * 1.5f + 0.5f;
        std::stringstream stream;
        stream << std::fixed << std::setprecision(1) << multiplier;
        mouseHeader->setSubtitle("x" + stream.str());
        Settings::instance().set_mouse_speed_multiplier(int(value * 100));
    });
    mouseSlider->setProgress(mouseProgress);
    setupMouseScrollSettings(mouseScrollHeader, mouseScrollSlider);

    inputOverlayButton->setText("streaming/mouse_input"_i18n);
    inputOverlayButton->registerClickAction([this](View* view) {
        this->dismiss([this]() {
            auto* overlay =
                new StreamingInputOverlay(this->streamView);
            Application::pushActivity(new Activity(overlay));
        });
        return true;
    });

    std::vector<std::string> keyboardTypes = {
        "settings/keyboard_compact"_i18n, "settings/keyboard_fullsized"_i18n};
    keyboardType->setText("settings/keyboard_type"_i18n);
    keyboardType->setData(keyboardTypes);
    switch (Settings::instance().get_keyboard_type()) {
        GET_SETTINGS(keyboardType, COMPACT, 0)
        GET_SETTINGS(keyboardType, FULLSIZED, 1)
        DEFAULT
    }
    keyboardType->getEvent()->subscribe([](int selected) {
        switch (selected) {
            SET_SETTING(0, set_keyboard_type(COMPACT))
            SET_SETTING(1, set_keyboard_type(FULLSIZED))
            DEFAULT
        }
    });

    std::vector<std::string> keyboardFingersOptions = {
        "3", "4", "5", "hints/off"_i18n};
    keyboardFingers->setText("settings/keyboard_fingers"_i18n);
    keyboardFingers->setData(keyboardFingersOptions);
    switch (Settings::instance().get_keyboard_fingers()) {
        GET_SETTINGS(keyboardFingers, 3, 0)
        GET_SETTINGS(keyboardFingers, 4, 1)
        GET_SETTINGS(keyboardFingers, 5, 2)
        GET_SETTINGS(keyboardFingers, -1, 3)
        DEFAULT
    }
    keyboardFingers->getEvent()->subscribe([](int selected) {
        switch (selected) {
            SET_SETTING(0, set_keyboard_fingers(3))
            SET_SETTING(1, set_keyboard_fingers(4))
            SET_SETTING(2, set_keyboard_fingers(5))
            SET_SETTING(3, set_keyboard_fingers(-1))
            DEFAULT
        }
    });

    touchscreenMouseMode->init("settings/touchscreen_mouse_mode"_i18n,
                               Settings::instance().touchscreen_mouse_mode(),
                               [](bool value) {
                                   Settings::instance().set_touchscreen_mouse_mode(value);
                               });
    
    swapStickToDpad->init("settings/swap_stick_to_dpad"_i18n, Settings::instance().swap_joycon_stick_to_dpad(),
                          [](bool value) { Settings::instance().set_swap_joycon_stick_to_dpad(value); });

    onscreenLogButton->init("streaming/show_logs"_i18n,
                            Settings::instance().write_log(), [](bool value) {
                                Settings::instance().set_write_log(value);
                                brls::Application::enableDebuggingView(value);
                            });

    debugButton->init("settings/stream_stats"_i18n,
                      {"hints/off"_i18n, "settings/stream_stats_compact"_i18n,
                       "settings/stream_stats_detailed"_i18n,
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                       "vplus/line"_i18n,
#endif
                      },
                      (int)Settings::instance().stream_stats_mode(),
                      [](int selected) {
                          Settings::instance().set_stream_stats_mode(
                              (StreamStatsMode)selected);
                      });

#ifdef __SWITCH2__
    powerProfileButton->init("settings/power"_i18n,
                             {"settings/power_auto"_i18n, "settings/power_battery_saver"_i18n,
                              "settings/power_performance"_i18n},
                             (int)Settings::instance().power_profile(),
                             [](int selected) {
                                 Settings::instance().set_power_profile((PowerProfile)selected);
                             });
#else
    powerProfileButton->removeFromSuperView(true);
#endif

#ifdef SUPPORT_UPSCALING
    if (!isVideoUpscalingSupported()) {
        imageAdjustmentsHeader->removeFromSuperView(true);
        ditheringButton->removeFromSuperView(true);
        upscalingButton->removeFromSuperView(true);
        upscalingModeButton->removeFromSuperView(true);
        rcasButton->removeFromSuperView(true);
    } else {
        auto updateDitheringControls = [this](bool enabled) {
            updateStrengthControl(ditheringButton, enabled,
                                  getDitheringStrengthText(
                                      Settings::instance().dithering_strength()));
        };
        auto updateRcasControls = [this](bool enabled) {
            updateStrengthControl(rcasButton, enabled,
                                  getRcasStrengthText(
                                      Settings::instance().rcas_strength()));
        };

        ditheringButton->init(
            "settings/dithering"_i18n, Settings::instance().dithering(),
            [updateDitheringControls](bool value) {
                Settings::instance().set_dithering(value);
                updateDitheringControls(value);
            });

        const float ditheringStrength = Settings::instance().dithering_strength();
        ditheringButton->getProgressEvent()->subscribe([this](float value) {
            const float strength = sliderProgressToDitheringStrength(value);
            Settings::instance().set_dithering_strength(strength);
            updateStrengthControl(ditheringButton,
                                  Settings::instance().dithering(),
                                  getDitheringStrengthText(strength));
        });
        ditheringButton->setProgress(
            ditheringStrengthToSliderProgress(ditheringStrength));
        updateDitheringControls(Settings::instance().dithering());

#if defined(PLATFORM_APPLE) && !defined(PLATFORM_TVOS)
        upscalingButton->removeFromSuperView(true);
        upscalingModeButton->init(
            "settings/upscaling"_i18n,
            {"hints/off"_i18n, "MetalFX", "FSR1"},
            (int)Settings::instance().upscaling_mode(),
            [](int value) { Settings::instance().set_upscaling_mode((UpscalingMode)value); });
#else
        upscalingModeButton->removeFromSuperView(true);
        upscalingButton->init(
            "settings/upscaling"_i18n, Settings::instance().upscaling(),
            [](bool value) { Settings::instance().set_upscaling(value); });
#endif
        rcasButton->init(
            "settings/rcas_sharpening"_i18n, Settings::instance().rcas(),
            [updateRcasControls](bool value) {
                Settings::instance().set_rcas(value);
                updateRcasControls(value);
            });

        const float rcasStrength = Settings::instance().rcas_strength();
        rcasButton->getProgressEvent()->subscribe([this](float value) {
            Settings::instance().set_rcas_strength(value);
            updateStrengthControl(rcasButton,
                                  Settings::instance().rcas(),
                                  getRcasStrengthText(value));
        });
        rcasButton->setProgress(rcasStrength);
        updateRcasControls(Settings::instance().rcas());
    }
#else
    imageAdjustmentsHeader->removeFromSuperView(true);
    ditheringButton->removeFromSuperView(true);
    upscalingButton->removeFromSuperView(true);
    upscalingModeButton->removeFromSuperView(true);
    rcasButton->removeFromSuperView(true);
#endif
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    Settings::instance().initializing_options(false);
    option_help::options(*this);
#endif
}

OptionsTab::~OptionsTab() { Settings::instance().save(); }

std::string
OptionsTab::getTextFromButtons(std::vector<ControllerButton> buttons) {
    std::string buttonsText;
    if (!buttons.empty()) {
        for (int i = 0; i < buttons.size(); i++) {
            buttonsText += brls::Hint::getKeyIcon(buttons[i], true);
            if (i < buttons.size() - 1)
                buttonsText += " + ";
        }
    } else {
        buttonsText = "hints/off"_i18n;
    }
    return buttonsText;
}

NVGcolor
OptionsTab::getColorFromButtons(const std::vector<brls::ControllerButton>& buttons) {
    Theme theme = Application::getTheme();
    return buttons.empty() ? theme["brls/text_disabled"]
                           : theme["brls/list/listItem_value_color"];
}

void OptionsTab::setupButtonsSelectorCell(brls::DetailCell* cell, const std::vector<ControllerButton>& buttons) {
    cell->setDetailText(getTextFromButtons(buttons));
    cell->setDetailTextColor(getColorFromButtons(buttons));
}
