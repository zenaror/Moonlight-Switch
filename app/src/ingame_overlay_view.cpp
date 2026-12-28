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
#include "foundation/Microphone.h"
#include "foundation/Touchpad.h"
#include "InputManager.hpp"
#include "streaming/switch/Headset.hpp"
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

class FoundationTab final : public brls::Box {
  public:
    FoundationTab(StreamingView* streamView, FoundationFeatures features);

  private:
    std::shared_ptr<int> bitrateLifetime = std::make_shared<int>(0);
};

FoundationTab::FoundationTab(StreamingView* streamView, FoundationFeatures features) {
    this->inflateFromXMLRes("xml/views/ingame_overlay/foundation_tab.xml");

    auto* adaptive = static_cast<brls::DetailCell*>(getView("adaptive_bitrate"));
    auto* bitrate = static_cast<brls::DetailCell*>(getView("runtime_bitrate"));
    auto* commands = static_cast<brls::DetailCell*>(getView("super_commands"));
    if (features.commands) {
        const auto list = streamView->getApp().commands;
        const auto data = GameStreamClient::instance().server_data(streamView->getHost());
        commands->setText("Super Commands");
        foundation::Endpoint endpoint{"https://" + data.address + ":" +
            std::to_string(data.httpsPort), data.pinnedKey, {}};
        commands->registerClickAction([endpoint, list](View*) {
            auto* session = MoonlightSession::activeSession();
            if (!session || !session->is_active()) return true;
            std::vector<std::string> labels;
            for (const auto& item : list) labels.push_back(item.label);
            auto* dropdown = new Dropdown("Super Commands", labels, [](int) {}, 0,
                [endpoint, list, generation = session->generation()](int index) {
                    if (index < 0 || size_t(index) >= list.size()) return;
                    auto* dialog = new Dialog("settings/cmd_confirm"_i18n + list[index].label + " [" + list[index].id + "]?");
                    dialog->addButton("common/cancel"_i18n, [] {});
                    dialog->addButton("settings/cmd_run"_i18n, [endpoint, list, index, generation] {
                        auto* active = MoonlightSession::activeSession();
                        if (!active || !active->is_active() || generation != active->generation()) return;
                        brls::async([endpoint, list, index] {
                            const bool ack = foundation::submitCommand(endpoint, list, index);
                            brls::sync([ack] {
                                brls::Application::notify(ack ? "settings/cmd_sent"_i18n : "settings/cmd_unknown"_i18n);
                            });
                        });
                    });
                    dialog->open();
                });
            Application::pushActivity(new Activity(dropdown));
            return true;
        });
    } else commands->removeFromSuperView(true);
    auto* pad = static_cast<brls::BooleanCell*>(getView("precision_pad"));
    if (features.touchpad) {
        pad->init("settings/precision_pad"_i18n, MoonlightInputManager::instance().precision, [](bool enabled) {
            auto& inputs = MoonlightInputManager::instance();
            inputs.releasePad();
            inputs.precision = enabled;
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
            [this, streamView, ready](int selected) {
                auto* active = MoonlightSession::activeSession();
                if (!active || !active->is_active()) return;
                if (!ready && selected == 1)
                    this->dismiss([streamView] { streamView->prepareHeadset(); });
                else if (ready && selected >= 0 && selected <= 2)
                    headset::select(static_cast<headset::State>(selected));
            });
    } else mic->removeFromSuperView(true);
    auto* fec = static_cast<brls::SelectorCell*>(getView("runtime_fec"));
    if (features.fec) {
        std::vector<std::string> modes{"settings/fec_host"_i18n, "settings/fec_auto"_i18n};
        fec->init("settings/fec_request"_i18n, modes, streamView->automaticFec() ? 1 : 0, [](int) {},
            [this, streamView](int selected) {
                if (selected < 0 || selected > 1) return;
                const bool automatic = selected == 1;
                if (streamView->automaticFec() != automatic)
                    this->dismiss([streamView, automatic] { streamView->reconnectFec(automatic); });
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
            [this, streamView](int selected) {
                if (selected < 0 || selected > 1) return;
                const int value = selected == 0 ? 30 : 60;
                if (streamView->activeFps() != value)
                    this->dismiss([streamView, value] { streamView->reconnectProfile(0, value); });
            });
        resolution->init("settings/res_request"_i18n, sizes,
            lines == 720 ? 0 : lines == 1080 ? 1 : 2, [](int) {}, [this, streamView](int selected) {
                if (selected < 0 || selected > 1) return;
                const int height = selected == 0 ? 720 : 1080;
                if (streamView->activeHeight() != height)
                    this->dismiss([streamView, height] { streamView->reconnectProfile(height, 0); });
            });
        const auto& settings = Settings::instance();
        const bool native = settings.resolution() == -1;
        if (streamView->hasProfileOverride() && settings.fps() <= 60 &&
            (native ? settings.native_resolution_scale() <= 100 : settings.resolution() <= 1080)) {
            restore->setText("settings/restore_profile"_i18n);
            restore->registerClickAction([this, streamView](View*) {
                this->dismiss([streamView] { streamView->reconnectProfile(0, 0); });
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
        auto valid = [weak = std::weak_ptr<int>(bitrateLifetime), generation = streamView->controlGeneration,
                      streamView] {
            return !weak.expired() && generation == streamView->controlGeneration;
        };
        auto refresh = [valid, streamView, names, adaptive, bitrate] {
            if (!valid()) return;
            const auto& state = streamView->bitrateState();
            adaptive->setDetailText(names[int(state.mode)]);
            bitrate->setText(state.mode == AbrMode::Off ? "settings/bitrate_target"_i18n :
                                                        "settings/abr_base"_i18n);
            bitrate->setDetailText(fmt::format("{:.1f} Mbps", state.base / 1000.));
        };
        adaptive->setText("settings/abr"_i18n);
        refresh();
        adaptive->registerClickAction([valid, streamView, names, refresh](View*) {
            if (!valid() || streamView->bitratePending) return true;
            const auto state = streamView->bitrateState();
            auto labels = names;
            for (size_t i = 1; i < labels.size(); ++i) {
                const auto range = foundation::abrRange(AbrMode(i), state.base, state.limit);
                labels[i] += fmt::format("    {:.1f} – {:.1f} Mbps", range.minimum / 1000.,
                                         range.maximum / 1000.);
            }
            auto* picker = new Dropdown("settings/abr"_i18n, labels, [](int) {}, int(state.mode),
                [valid, streamView, refresh, state](int choice) {
                    if (!valid() || choice < 0 || choice > int(AbrMode::LowLatency) ||
                        choice == int(state.mode)) return;
                    streamView->changeBitrate(AbrMode(choice), state.base, refresh);
                });
            Application::pushActivity(new Activity(picker));
            return true;
        });
        bitrate->registerClickAction([valid, streamView, refresh](View*) {
            if (!valid() || streamView->bitratePending) return true;
            const auto state = streamView->bitrateState();
            std::vector<int> rates{500, 1000, 2000, 3000, 4000, 5000, 6000, 8000, 10000,
                12000, 15000, 20000, 25000, 30000, 40000, 50000, 75000,
                state.limit, state.base, Settings::instance().bitrate()};
            std::sort(rates.begin(), rates.end());
            rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
            rates.erase(std::upper_bound(rates.begin(), rates.end(), state.limit), rates.end());
            std::vector<std::string> options;
            for (int rate : rates) options.push_back(fmt::format("{:.1f} Mbps", rate / 1000.));
            const int current = int(std::lower_bound(rates.begin(), rates.end(), state.base) - rates.begin());
            auto* picker = new Dropdown(state.mode == AbrMode::Off ? "settings/bitrate_target"_i18n :
                "settings/abr_base"_i18n, options, [](int) {}, current,
                [valid, streamView, refresh, rates, state](int selected) {
                    if (!valid() || selected < 0 || size_t(selected) >= rates.size() ||
                        rates[selected] == state.base) return;
                    streamView->changeBitrate(state.mode, rates[selected], refresh);
                });
            Application::pushActivity(new Activity(picker));
            return true;
        });
    } else {
        bitrate->removeFromSuperView(true);
        adaptive->removeFromSuperView(true);
    }
}
} // namespace
#endif

// MARK: - Ingame Overlay View
IngameOverlay::IngameOverlay(StreamingView* streamView)
    : streamView(streamView) {
    this->inflateFromXMLRes("xml/views/ingame_overlay/overlay.xml");
    auto* tabs = static_cast<brls::TabFrame*>(getView("stream_tabs"));

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // TabFrame builds the first tab synchronously in pushActivity. Open the
    // smaller controls first to avoid stalling the video queue on the Switch.
    const auto data = GameStreamClient::instance().server_data(streamView->getHost());
    if (data.foundationCandidate && data.paired) {
        const FoundationFeatures features{
            !data.bitrateClient.empty() && streamView->bitrateState().base >= 500,
            foundationFecActive(), foundationMicAvailable(),
            (LiGetHostFeatureFlags() & FOUNDATION_PAD_FRAMES) != 0,
            !streamView->getApp().commands.empty()};
        if (features.any()) {
            tabs->addTab("Foundation", [streamView, features] {
                return new FoundationTab(streamView, features);
            });
        }
    }
#endif
    // Scope the factories to this overlay, never to a global session pointer.
    tabs->addTab("streaming/options"_i18n, [streamView] { return new OptionsTab(streamView); });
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
OptionsTab::OptionsTab(StreamingView* streamView) : streamView(streamView) {
    this->inflateFromXMLRes("xml/views/ingame_overlay/options_tab.xml");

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
                       "settings/stream_stats_detailed"_i18n},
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
