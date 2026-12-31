//
//  streaming_view.cpp
//  Moonlight
//
//  Created by Даниил Виноградов on 27.05.2021.
//

#ifdef __SWITCH__
#include <borealis/platforms/switch/switch_input.hpp>
#endif

#include "streaming_view.hpp"
#ifdef __SWITCH2__
#include "streaming/video/Vulkan/Switch2VulkanContext.hpp"
#include "Switch2Clocks.hpp"
#endif
#include "AVFrameHolder.hpp"
#include "InputManager.hpp"
#include "click_gesture_recognizer.hpp"
#include "helper.hpp"
#include "ingame_overlay_view.hpp"
#include <cmath>
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "streaming/switch/Headset.hpp"
#include "streaming/switch/StreamPreferences.hpp"
#include "streaming/switch/RtpStats.hpp"
#include "foundation/FrameBytes.h"
#include <optional>
#include "foundation/Microphone.h"
#include "foundation/FoundationFec.h"
#include "libgamestream/AppCommands.hpp"
#include <malloc.h>
#include <switch.h>
#endif
#include "streaming_input_overlay.hpp"
#include "two_finger_scroll_recognizer.hpp"
#include <Limelight.h>
#include <algorithm>
#include <chrono>
#include <nanovg.h>

#if defined(__SDL3__)
#include <SDL3/SDL.h>
#elif defined(__SDL2__)
#include <SDL2/SDL.h>
#endif

using namespace brls;

#ifdef PLATFORM_TVOS
extern void updatePreferredDisplayMode(bool streamActive);
#endif

void setBottomBarStatus(const char *value) {
#if defined(__SDL2__) || defined(__SDL3__)
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, value);
#endif
}

void overrideButtonsIfNeeded(bool value)
{
#ifdef PLATFORM_SWITCH
    auto* input = static_cast<SwitchInputManager*>(brls::Application::getPlatform()->getInputManager());
    input->setHalfJoyConMappingEnabled(value);
    input->setScreenshotButtonOverrideMode(ButtonOverrideMode::NONE);
    input->setHomeButtonOverrideMode(ButtonOverrideMode::NONE);
#ifdef __SWITCH2__
    input->setChatButtonOverrideMode(ButtonOverrideMode::NONE);
#endif
    if (!value)
        return;

    switch (Settings::instance().get_overlay_system_button())
    {
        case ButtonOverrideType::NONE:
            break;
        case ButtonOverrideType::HOME:
            input->setHomeButtonOverrideMode(ButtonOverrideMode::CUSTOM_EVENT);
            break;
        case ButtonOverrideType::SCREENSHOT:
            input->setScreenshotButtonOverrideMode(ButtonOverrideMode::CUSTOM_EVENT);
            break;
        case ButtonOverrideType::CHAT:
#ifdef __SWITCH2__
            input->setChatButtonOverrideMode(ButtonOverrideMode::CUSTOM_EVENT);
#endif
            break;
    }

    switch (Settings::instance().get_guide_system_button())
    {
        case ButtonOverrideType::NONE:
            break;
        case ButtonOverrideType::HOME:
            input->setHomeButtonOverrideMode(ButtonOverrideMode::GUIDE_BUTTON);
            break;
        case ButtonOverrideType::SCREENSHOT:
            input->setScreenshotButtonOverrideMode(ButtonOverrideMode::GUIDE_BUTTON);
            break;
        case ButtonOverrideType::CHAT:
#ifdef __SWITCH2__
            input->setChatButtonOverrideMode(ButtonOverrideMode::GUIDE_BUTTON);
#endif
            break;
    }
#endif
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void StreamingView::prepareProfiles(const SERVER_DATA& server) {
    using switch_settings::Option;
    foundationHost = server.foundationCandidate && server.paired ? server.profileId : std::string{};
    const bool otherApp = server.currentGame && server.currentGame != app.app_id;
    if (otherApp) {
        // A shortcut resumed another game. Never import the shortcut's profile.
        app.commands.clear();
        app.menuKnown = true;
        launch = {};
    }
    if (!foundationHost.empty()) {
        legacyAim = game::profiles().aim(foundationHost, otherApp ? server.currentGame : app.app_id);
    }
    reloadHostTools();
    if (foundationHost.empty()) {
        launch = {};
        return;
    }
    const auto options = Settings::instance().host_options(host);
    auto global = game::defaults();
    const auto defaultMode = global.mode;
    const auto mode = game::profiles().hostAbr(foundationHost);
    if (mode) global.mode = launch.profile.mode = *mode;
    const int limit = server.abrCapabilities.hostLimit;
    auto initial = launch.resolve(foundationHost, server.route(), server.currentGame != 0,
                                  global, Application::windowHeight, options, limit);
    if (initial.valid()) {
        if (!launch.temporaryDisplay) {
            // Keep the underlying profile so Restore can also clear overrides
            // that were selected during an earlier session.
            initial.height = launch.profile.height;
            initial.fps = launch.profile.fps;
            session->setHostDisplay(options[Option::Height].value_or(0), options[Option::Fps].value_or(0));
        }
        session->setInitialProfile(initial, launch.suggestedKbps > 0 || options[Option::Bitrate].has_value(), limit);
        rememberProfile = !server.currentGame && !game::profiles().find(foundationHost, app.app_id);
        if (rememberProfile) launch.profile.mode = defaultMode;
    } else if (mode) {
        session->setBitrateBase(session->initialProfile().kbps, *mode);
    }
}

StreamingView::StreamingView(const Host& host, const AppInfo& app, const game::Launch& choice)
    : launch(choice), host(host), app(app) {
    Settings::instance().begin_host_options(host);
    Application::enableDebuggingView(Settings::instance().write_log());
    MoonlightInputManager::instance().resetPad();
    MoonlightInputManager::instance().setAim({});
    headset::setGainDb(0);
#else
StreamingView::StreamingView(const Host& host, const AppInfo& app) : host(host), app(app) {
#endif
    Application::getPlatform()->disableScreenDimming(true);
#ifdef __SWITCH2__
    clocks = std::make_unique<Switch2Clocks>();
#endif

    setFocusable(true);
    setHideHighlight(true);
    loader = new LoadingOverlay(this);

    keyboardHolder = new Box(Axis::COLUMN);
    keyboardHolder->detach();
    keyboardHolder->setJustifyContent(JustifyContent::FLEX_END);
    keyboardHolder->setAlignItems(AlignItems::STRETCH);
    addView(keyboardHolder);

    session = new MoonlightSession(host.preferred_address(), app.app_id);

#ifdef PLATFORM_TVOS
        updatePreferredDisplayMode(true);
#endif

    ASYNC_RETAIN
    GameStreamClient::instance().connect(
        host, [ASYNC_TOKEN](GSResult<SERVER_DATA> result) {
            ASYNC_RELEASE
            if (terminated) return;
            if (!result.isSuccess()) {
                showError(result.error(), [this]() { terminate(false); });
                return;
            }

            session->set_address(
                GameStreamClient::instance().active_address(this->host));
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            prepareProfiles(result.value());
#endif

            ASYNC_RETAIN
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            session->start([ASYNC_TOKEN, generation = session->generation()](GSResult<bool> result) {
#else
            session->start([ASYNC_TOKEN](GSResult<bool> result) {
#endif
                ASYNC_RELEASE

                if (terminated) return;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                // The replacement owns the spinner even if the old worker
                // only finishes its cancellation on this frame.
                if (session->generation() != generation) return;
#endif
                loader->setHidden(true);
                if (result.code() == GS_CANCELLED) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                    // finishExit() must still show the original error, if any.
                    if (session->is_terminated()) return;
                    // The endpoint changed while this launch was in flight.
                    terminate(false);
#endif
                    return;
                }
                if (!result.isSuccess()) {
                    showError(result.error(), [this]() { terminate(false); });
                }
            }, result.value().isSunshine());
        });

    // Subscribed once here, not in onFocusGained, which runs again every time
    // an overlay closes.
    windowFocusSubscription =
        Application::getWindowFocusChangedEvent()->subscribe(
            [this](bool focused) { this->onWindowFocusChanged(focused); });

    MoonlightInputManager::instance().reloadButtonMappingLayout();

    static bool lMouseKeyGate = false;
    static bool lMouseKeyUsed = false;
    addGestureRecognizer(new FingersGestureRecognizer([](){
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                             if (MoonlightInputManager::instance().localTouchMode()) return -1;
#endif
                             return Settings::instance().get_keyboard_fingers();
                         }, [this] { addKeyboard(); }));

    addGestureRecognizer(
        new ClickGestureRecognizer(1, [](TapGestureStatus status) {
            if (Settings::instance().touchscreen_mouse_mode()
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                || MoonlightInputManager::instance().localTouchMode()
#endif
            ) return;

            if (status.state == brls::GestureState::END) {
                Logger::debug("Left mouse click");
                MoonlightInputManager::leftMouseClick();
                lMouseKeyGate = true;
                delay(200, [] { lMouseKeyGate = false; });
            }
        }));

    addGestureRecognizer(
        new ClickGestureRecognizer(2, [](TapGestureStatus status) {
            if (Settings::instance().touchscreen_mouse_mode()
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                || MoonlightInputManager::instance().localTouchMode()
#endif
            ) return;

            if (status.state == brls::GestureState::END) {
                Logger::debug("Right mouse click");
                MoonlightInputManager::rightMouseClick();
            }
        }));

    addGestureRecognizer(new PanGestureRecognizer(
        [this](PanGestureStatus status, Sound* sound) {
            static bool overlayTriggered = false;

            // Close keyboard by swiping outside of it
            if (status.state == brls::GestureState::START) {
                removeKeyboard();
                overlayTriggered = false;
            }

            // Open overlay by swipe from left screen corner
            bool hasControllers = Application::getPlatform()->getInputManager()->getControllersConnectedCount() > 0;
            if (!hasControllers && !overlayTriggered && status.state == brls::GestureState::STAY && status.startPosition.x < 100 && status.position.x > 200) {
                overlayTriggered = true;
                auto overlay = new IngameOverlay(this);
                Application::pushActivity(new Activity(overlay));
            }

            if (Settings::instance().touchscreen_mouse_mode()
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                || MoonlightInputManager::instance().localTouchMode()
#endif
            ) return;

            if (status.state == brls::GestureState::UNSURE && lMouseKeyGate) {
                lMouseKeyGate = false;
                lMouseKeyUsed = true;
            } else if (status.state == brls::GestureState::START) {
                if (lMouseKeyUsed) {
//                    Logger::debug("Pressed key at {}", status.state);
                    LiSendMouseButtonEvent(BUTTON_ACTION_PRESS,
                                           BUTTON_MOUSE_LEFT);
                }
            } else if (status.state == brls::GestureState::STAY) {
                brls::RawMouseState mouseState;
                Application::getPlatform()->getInputManager()->updateMouseStates(&mouseState);
                // Dirty hack to not update pan if mouse left button is pressed, because pan gesture recognizer will append its speed with raw mouse value
                // Need to improve gesture recognizers to determine the input source and ignore it for mouse
                if (!mouseState.leftButton) {
                    MoonlightInputManager::instance().updateTouchScreenPanDelta(
                            status);
                }
            } else if (lMouseKeyUsed) {
//                Logger::debug("Release key at {}", status.state);
                LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE,
                                       BUTTON_MOUSE_LEFT);
                lMouseKeyUsed = false;
            }
        },
        PanAxis::ANY));

    scrollTouchRecognizer = new TwoFingerScrollGestureRecognizer(
            [this](TwoFingerScrollState state) {
                if (Settings::instance().touchscreen_mouse_mode()
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                || MoonlightInputManager::instance().localTouchMode()
#endif
            ) return;

                if (state.state == brls::GestureState::START)
                    this->touchScrollCounter = 0;

                int threshold = int(state.delta.y / 25);
                if (threshold != this->touchScrollCounter) {
                    Logger::debug("Scroll on: {}",
                                  threshold - this->touchScrollCounter);
                    int invert = Settings::instance().swap_mouse_scroll() ? -1 : 1;
                    const int scrollCount = threshold - this->touchScrollCounter;
                    MoonlightInputManager::instance().sendMouseScroll({0, static_cast<float>(scrollCount * invert)});
                    this->touchScrollCounter = threshold;
                }
            });
    addGestureRecognizer(scrollTouchRecognizer);

    keysSubscription =
        Application::getPlatform()
            ->getInputManager()
            ->getKeyboardKeyStateChanged()
            ->subscribe([this, host, app](brls::KeyState state) {
                if (state.key == BRLS_KBD_KEY_ESCAPE) {
                    static std::chrono::high_resolution_clock::time_point
                        clock_counter;
                    static bool buttonState = false;
                    static bool used = false;

                    auto duration =
                        std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::high_resolution_clock::now() -
                            clock_counter);

                    if (!buttonState && state.pressed) {
                        buttonState = true;
                        clock_counter =
                            std::chrono::high_resolution_clock::now();
                    } else if (buttonState && !state.pressed) {
                        buttonState = false;
                        used = false;
                    } else if (buttonState && duration.count() >= 2 && !used) {
                        used = true;

                        auto overlay = new IngameOverlay(this);
                        Application::pushActivity(new Activity(overlay));
                    }
                }
            });
}

void StreamingView::onFocusGained() {
#ifdef __SWITCH2__
    if (auto* context = Switch2VulkanContext::current())
        context->setFrameDriven(true);
#endif
    Box::onFocusGained();

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // Popping a dialog can briefly restore focus to a dead stream.
    if (terminated || session->is_terminated()) return;
#endif
    MoonlightInputManager::instance().setInputEnabled(true);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    refreshWheel();
#endif
    MoonlightInputManager::instance().setRumbleEnabled(windowFocused && !terminated);

    if (!blocked) {
        blocked = true;
        Application::blockInputs(true);
    }

    tempInputLock = true;
    ASYNC_RETAIN
    delay(300, [ASYNC_TOKEN]() {
        ASYNC_RELEASE
        this->tempInputLock = false;
    });

    Application::getPlatform()->getInputManager()->setPointerLock(true);

    overrideButtonsIfNeeded(true);
    setBottomBarStatus("1");

    scrollTouchRecognizer->forceReset();
}

void StreamingView::onFocusLost() {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    cancelWheel();
#endif
#ifdef __SWITCH2__
    if (auto* context = Switch2VulkanContext::current())
        context->setFrameDriven(false);
#endif
    Box::onFocusLost();

    MoonlightInputManager::instance().setInputEnabled(false);
    MoonlightInputManager::instance().setRumbleEnabled(false);
    MoonlightInputManager::instance().dropInput();

    if (blocked) {
        blocked = false;
        Application::unblockInputs();
    }

    removeKeyboard();
    Application::getPlatform()->getInputManager()->setPointerLock(false);

    overrideButtonsIfNeeded(false);
    setBottomBarStatus("2");

    if (bottombarDelayTask != -1)
        cancelDelay(bottombarDelayTask);
}

void StreamingView::onWindowFocusChanged(bool focused) {
    if (windowFocused == focused)
        return;

    windowFocused = focused;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (!focused) {
        statsText.clear();
        cancelWheel();
        cancelCommands();
    }
#endif
    Logger::info("StreamingView: window focus {}", focused ? "gained" : "lost");

    if (!focused) {
        // HOME menu or console sleep: stop sending input and stop rendering
        // before the graphics service goes away underneath the session.
        MoonlightInputManager::instance().dropInput();
    }
    MoonlightInputManager::instance().setRumbleEnabled(focused && this->focused && !terminated);

#ifdef __SWITCH2__
    if (!focused)
        clocks->release("focus");
#endif

    session->set_suspended(!focused);
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void StreamingView::updateReconnectIndicator() {
    if (controlGeneration != session->generation()) {
        // A new stream can publish the same window number as the previous
        // one. Its first loss delta must start from its own zero baseline.
        statsText.clear();
        frameCounterSecond = 0;
        frameCounterLostBase = 0;
        frameCounterLost = 0;
        if (controlGeneration && !session->is_active() && !reconnectLoading) {
            reconnectLoading = true;
            loader->setHidden(false);
        }
    }
    if (reconnectLoading && session->is_active()) {
        reconnectLoading = false;
        loader->setHidden(true);
    }
}
#endif

void StreamingView::draw(NVGcontext* vg, float x, float y, float width,
                         float height, Style style, FrameContext* ctx) {
    // Off screen, run nothing: no stream, input or overlays. This comes before
    // the termination check so a session dropped because the console turned
    // wifi off for sleep is not torn down while the compositor is stopped; the
    // check below picks it up on the first frame back.
    if (!windowFocused)
        return;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (terminated || session->is_terminated()) {
        finishExit();
        return;
    }
#else
    if (session->is_terminated()) {
        reportTermination();
        return;
    }
#endif

    session->draw(vg, (int) width, (int) height);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    updateReconnectIndicator();
    if (controlGeneration != session->generation()) {
        // Never forward a previous session's pending contacts to a new host.
        MoonlightInputManager::instance().resetPad();
        cancelWheel();
        controlGeneration = session->generation();
        cancelCommands();
        if (abrChannel) abrChannel->cancelled = true;
        abrChannel.reset();
        abr = {};
        bitratePending = false;
        refreshBitrate = {};
    }
    if (session->is_active()) KeyboardView::retryReleases();
    if (!abr.base && session->is_active()) {
        confirmVideo();
        restoreTouchMode();
        const auto data = GameStreamClient::instance().server_data(host);
        // Favorites and direct launches have no app-list metadata.
        if (!app.menuKnown && foundation::canReadMenu(data, app.app_id)) checkCommands();
        abr = foundation::AbrState(session->requested_config().bitrate, 100000, data.abrCapabilities);
        const auto mode = session->initialProfile().mode;
        if (mode != foundation::AbrMode::Off && !data.bitrateClient.empty())
            changeBitrate(mode, abr.base, BitrateRequest::Restore);
    }
    if (headset::state() == headset::Live) {
        nvgSave(vg);
        nvgFontSize(vg, 20);
        nvgFontFaceId(vg, Application::getFont(FONT_REGULAR));
        nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, width - 151, 12, 137, 30, 6);
        nvgFillColor(vg, nvgRGBA(175, 0, 22, 230));
        nvgFill(vg);
        nvgFillColor(vg, nvgRGBA(255, 255, 255, 255));
        nvgText(vg, width - 102, 27, "MIC", nullptr);
        const auto level = headset::outputPeak();
        const float fraction = std::sqrt(float(level) / 32768.f);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, width - 92, 23, 66, 8, 4);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, 110));
        nvgFill(vg);
        if (fraction > 0) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, width - 92, 23, 66 * fraction, 8, 4);
            nvgFillColor(vg, level >= 31600 ? nvgRGB(255, 210, 56) : nvgRGB(255, 255, 255));
            nvgFill(vg);
        }
        nvgRestore(vg);
    }
    if (adaptiveEnabled() && blocked && session->is_active() && !bitratePending) sampleAdaptive();
#endif
#ifdef __SWITCH2__
    updateClocks();
#endif

    bool localWheel = false;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    localWheel = handleWheel();
#endif
    if (!localWheel) {
        if (!tempInputLock && session->is_active())
            handleInput();
        handleDisconnectCombo();
        if (terminated)
            return;
        handleOverlayCombo();
        handleMouseInputCombo();
    }

    if (session->connection_status_is_poor()) {
        nvgFontSize(vg, 20);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);

        nvgFontBlur(vg, 3);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, 255));
        nvgFontFaceId(vg, Application::getFont(FONT_REGULAR));
        nvgText(vg, 50, height - 28, "\uE140 Bad connection...", nullptr);

        nvgFontBlur(vg, 0);
        nvgFillColor(vg, nvgRGBA(255, 255, 255, 255));
        nvgFontFaceId(vg, Application::getFont(FONT_REGULAR));
        nvgText(vg, 50, height - 28, "\uE140 Bad connection...", nullptr);
    }

    if (session->use_hdr() != m_use_hdr) {
        m_use_hdr = session->use_hdr();

#ifdef PLATFORM_TVOS
        updatePreferredDisplayMode(true);
#endif
    }

    const auto statsMode = Settings::instance().stream_stats_mode();
    bool showStats = statsMode != StreamStatsMode::OFF;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    showStats = showStats && session->is_active();
    const bool detailed = statsMode == StreamStatsMode::DETAILED;
    if (lastStatsMode != statsMode) {
        lastStatsMode = statsMode;
        statsText.clear();
    }
    const bool line = showStats && statsMode == StreamStatsMode::LINE;
    const bool measureLow = line && (preferences.metrics & vplus::Low);
    if (measureLow != collectingPresented) {
        collectingPresented = measureLow;
        AVFrameHolder::instance().collectPresented(measureLow);
    }
    if (line) {
        drawLine(vg, width, height);
        showStats = false;
    }
    if (collectingTiming != detailed) {
        collectingTiming = detailed;
        AVFrameHolder::instance().collectTiming(detailed);
    }
#endif
    if (showStats) {
        // The stats only change a few times a second; formatting them and
        // laying the text out twice (blurred shadow + text) every frame cost
        // a noticeable part of the frame. Rebuild the text every 250 ms and
        // draw it once over a plain backdrop.
        nvgFontFaceId(vg, Application::getFont(FONT_REGULAR));
        nvgFontSize(vg, 20);
        nvgFontBlur(vg, 0);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BOTTOM);

        const auto statsNow = std::chrono::steady_clock::now();
        if (statsText.empty() ||
            statsNow - statsTextTime >= std::chrono::milliseconds(250)) {
            statsText = statsMode == StreamStatsMode::COMPACT
                            ? buildCompactStatsText() + "\n" + buildFrameCounterText()
                            : buildFrameCounterText() + "\n" + buildStatsText();
            statsTextTime = statsNow;
            nvgTextBoxBounds(vg, 20, 30, width, statsText.c_str(), nullptr,
                             statsBounds);
        }

        nvgBeginPath(vg);
        nvgRect(vg, statsBounds[0] - 6, statsBounds[1] - 4,
                statsBounds[2] - statsBounds[0] + 12,
                statsBounds[3] - statsBounds[1] + 8);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, 170));
        nvgFill(vg);

        nvgFillColor(vg, nvgRGBA(0, 255, 0, 255));
        nvgTextBox(vg, 20, 30, width, statsText.c_str(), nullptr);
    }

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (wheel.blocking()) drawWheel(vg, width, height);
#endif
    Box::draw(vg, x, y, width, height, style, ctx);
}

static std::string videoFormatName(int format) {
    std::string name = "H.264";
    if (format & VIDEO_FORMAT_MASK_AV1)
        name = "AV1";
    else if (format & VIDEO_FORMAT_MASK_H265)
        name = "HEVC";
    if (format & VIDEO_FORMAT_MASK_10BIT)
        name += " 10-bit";
    return name;
}

static int videoFormatMask(VideoCodec codec) {
    switch (codec) {
    case H265:
        return VIDEO_FORMAT_MASK_H265;
    case AV1:
        return VIDEO_FORMAT_MASK_AV1;
    default:
        return VIDEO_FORMAT_MASK_H264;
    }
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "foundation/Bitrate.hpp"
#include "foundation/FoundationFec.h"

void StreamingView::cancelCommands() {
    if (commandTask) *commandTask = true;
    commandTask.reset();
}

void StreamingView::checkCommands(std::optional<foundation::Command> confirmed) {
    if (terminated || commandTask || !windowFocused || !session->is_active()) return;
    const auto data = GameStreamClient::instance().server_data(host);
    if (!foundation::canReadMenu(data, app.app_id)) return;
    const auto generation = session->generation();
    commandTask = std::make_shared<std::atomic_bool>(false);
    ASYNC_RETAIN
    brls::async([ASYNC_TOKEN, generation, data, id = app.app_id, confirmed, task = commandTask] {
        auto menu = *task ? std::nullopt : foundation::readAppMenu(data, id);
        brls::sync([ASYNC_TOKEN, generation, data, confirmed, task, menu = std::move(menu)]() mutable {
            ASYNC_RELEASE
            if (*task || session->generation() != generation) return;
            commandTask.reset();
            if (terminated || !session->is_active()) return;
            const auto* current = GameStreamClient::instance().cachedServer(host);
            if (!current || !foundation::sameMenu(data, *current, app.app_id)) return;
            if (!menu) {
                if (confirmed) Application::notify("settings/cmd_unavailable"_i18n);
                return;
            }
            app.commands = std::move(*menu);
            app.menuKnown = true;
            if (!confirmed) return;
            const auto index = foundation::matchCommand(app.commands, *confirmed);
            if (index == app.commands.size()) {
                Application::notify("settings/cmd_unavailable"_i18n);
                return;
            }
            // Resolve the confirmed name and ID against the latest list,
            // never against an old index. No retry on an uncertain reply.
            sendCommand({data.route(), data.pinnedKey, {}}, index);
        });
    });
}

void StreamingView::sendCommand(const foundation::Endpoint& endpoint, size_t index) {
    const auto generation = session->generation();
    commandTask = std::make_shared<std::atomic_bool>(false);
    ASYNC_RETAIN
    brls::async([ASYNC_TOKEN, generation, endpoint, index, task = commandTask, list = app.commands] {
        const bool ack = !*task && foundation::submitCommand(endpoint, list, index);
        brls::sync([ASYNC_TOKEN, generation, task, ack] {
            ASYNC_RELEASE
            if (*task || session->generation() != generation) return;
            commandTask.reset();
            if (!terminated && session->is_active())
                Application::notify(ack ? "settings/cmd_sent"_i18n : "settings/cmd_unknown"_i18n);
        });
    });
}

void StreamingView::resetAdaptiveWindow() {
    adaptive.reset();
    const auto& stats = session->session_stats()->video_decode_stats;
    lastReceived = stats.total_received_frames;
    lastLost = stats.network_dropped_frames;
    lastPublishedMs = stats.publishedAtMs;
    nextWindow = std::chrono::steady_clock::now() + std::chrono::seconds(1);
}

void StreamingView::sampleAdaptive() {
    const auto now = std::chrono::steady_clock::now();
    if (now < nextWindow) return;
    const auto& stats = session->session_stats()->video_decode_stats;
    if (now - nextWindow > std::chrono::seconds(2) ||
        stats.publishedAtMs < lastPublishedMs ||
        stats.total_received_frames < lastReceived || stats.network_dropped_frames < lastLost) {
        resetAdaptiveWindow();
        return;
    }
    bool fecGap = false;
    const auto fec = foundationFecActive() ? foundationFecReadWindow(&fecGap) : 0;
    // The decoder publishes about every 500 ms, independently of UI ticks.
    // Measure the same interval as the frame counters, including quiet time.
    const foundation::Window window{stats.total_received_frames - lastReceived,
        stats.network_dropped_frames - lastLost, stats.current_received_fps,
        stats.current_decoded_fps, stats.current_decoding_time, session->connection_status_is_poor(),
        fecGap || uint64_t(uint32_t(fec)) * 200 > (fec >> 32),
        lastPublishedMs ? stats.publishedAtMs - lastPublishedMs : 0};
    lastReceived = stats.total_received_frames;
    lastLost = stats.network_dropped_frames;
    lastPublishedMs = stats.publishedAtMs;
    nextWindow = now + std::chrono::seconds(1);
    const int fps = session->stream_fps();
    const int local = adaptive.next(abr.target, abr.range(), fps, window, abr.mode);
    // Feedback v1 can raise bitrate on its own. Withhold a growth sample if
    // the decoder or FEC needs headroom, or when a desktop is nearly idle.
    const bool report = abr.remote &&
        adaptive.shouldReport(abr.target, abr.range(), fps, window, local < abr.target);
    if (!report && local == abr.target) return;
    uint32_t rtt = 0, variance = 0;
    if (report) {
        LiGetEstimatedRttInfo(&rtt, &variance);
        if (collectingTiming) AVFrameHolder::instance().markFeedback();
    }
    submitBitrate([window, rtt, target = report ? 0 : local](auto& channel, auto& state) {
        return state.update(channel, window, rtt, target);
    });
}

void StreamingView::saveOption(switch_settings::Option key, int value) {
    auto& settings = Settings::instance();
    auto options = settings.host_options(host);
    options[key] = value;
    settings.save_stream_options(host, options);
}

void StreamingView::reconnectFec(bool automatic) {
    if (bitratePending || terminated || session->generation() != controlGeneration ||
        !session->is_active() || !foundationFecActive() || foundationHost.empty()) return;
    if (session->automaticFec() == automatic) {
        saveOption(switch_settings::Option::Fec, automatic);
        return;
    }
    session->reconnectFec(automatic);
    if (session->generation() != controlGeneration)
        pendingVideo = VideoEdit{session->generation(), switch_settings::Option::Fec, int(automatic)};
}

void StreamingView::reconnectProfile(int height, int fps) {
    using switch_settings::Option;
    if (bitratePending || terminated || session->generation() != controlGeneration ||
        !session->is_active() || !foundationFecActive() || foundationHost.empty()) return;
    if ((height && !switch_settings::HostOptions::accepts(Option::Height, height)) ||
        (fps && !switch_settings::HostOptions::accepts(Option::Fps, fps)) || (height && fps)) return;
    // Selecting the current Native size explicitly pins it for this host,
    // including future dock changes. No stream interruption is necessary.
    if ((height && height == session->stream_height()) || (fps && fps == session->stream_fps())) {
        session->setHostDisplay(height, fps);
        saveOption(height ? Option::Height : Option::Fps, height ? height : fps);
        return;
    }
    session->reconnectProfile(height, fps);
    if (session->generation() != controlGeneration) {
        const auto key = height ? Option::Height : fps ? Option::Fps : Option::Count;
        pendingVideo = VideoEdit{session->generation(), key, height ? height : fps};
    }
}

void StreamingView::confirmVideo() {
    using switch_settings::Option;
    if (!pendingVideo) return;
    const auto edit = *pendingVideo;
    pendingVideo.reset();
    if (edit.generation != session->generation() || !session->is_active() ||
        !foundationFecActive() || foundationHost.empty()) return;
    // Save only a successful explicit change. Automatic retries, display
    // transitions and rejected requests cannot become host settings.
    if (edit.key == Option::Count) {
        if (session->hasProfileOverride()) return;
        auto& settings = Settings::instance();
        auto options = settings.host_options(host);
        options[Option::Height].reset();
        options[Option::Fps].reset();
        settings.save_stream_options(host, options);
    } else if ((edit.key == Option::Height && session->stream_height() == edit.value) ||
               (edit.key == Option::Fps && session->stream_fps() == edit.value) ||
               (edit.key == Option::Fec && int(session->automaticFec()) == edit.value)) {
        saveOption(edit.key, edit.value);
    }
}

bool StreamingView::rememberAbrMode() {
    if (!foundationHost.empty() && game::profiles().saveHostAbr(foundationHost, abr.mode)) return true;
    Application::notify("app_list/save_failed"_i18n);
    return false;
}

void StreamingView::selectAbrMode(foundation::AbrMode mode) {
    if (bitratePending || terminated || !session->is_active()) return;
    // After a feedback failure Off is already checked. Explicitly picking
    // that row should still replace the host preference, without a new RPC.
    if (mode == abr.mode) {
        rememberAbrMode();
        return;
    }
    changeBitrate(mode, abr.base, BitrateRequest::SelectMode);
}

void StreamingView::changeBitrateBase(int base) {
    if (bitratePending || terminated || !session->is_active() || session->generation() != controlGeneration) return;
    if (base == abr.base) {
        saveOption(switch_settings::Option::Bitrate, base);
        session->keepManualRate();
        return;
    }
    changeBitrate(abr.mode, base, BitrateRequest::SetBase);
}

void StreamingView::changeBitrate(foundation::AbrMode mode, int base, BitrateRequest request) {
    submitBitrate([mode, base](auto& channel, auto& state) {
        return state.select(channel, mode, base);
    }, request);
}

void StreamingView::submitBitrate(
    std::function<bool(foundation::AbrChannel&, foundation::AbrState&)> task,
    BitrateRequest request) {
    if (bitratePending || terminated || !session->is_active()) return;
    if (!abrChannel) {
        const auto data = GameStreamClient::instance().server_data(host);
        if (data.bitrateClient.empty()) return;
        abrChannel = foundation::makeAbrChannel({"https://" + data.address + ":" +
            std::to_string(data.httpsPort), data.pinnedKey, data.bitrateClient});
    }
    const auto generation = session->generation();
    bitratePending = true;
    ASYNC_RETAIN
    brls::async([ASYNC_TOKEN, generation, channel = abrChannel, state = abr, task, request]() mutable {
        const bool accepted = task(*channel, state);
        brls::sync([ASYNC_TOKEN, generation, accepted, state, request] {
            ASYNC_RELEASE
            if (terminated || session->generation() != generation) return;
            bitratePending = false;
            if (!session->is_active()) return;
            const bool feedback = request == BitrateRequest::Feedback;
            const bool switchedToLocal = accepted && feedback && abr.remote && !state.remote;
            const bool stopped = adaptiveEnabled() && state.mode == foundation::AbrMode::Off;
            abr = state;
            if (!feedback) {
                if (accepted || stopped) {
                    const auto& initial = session->initialProfile();
                    // A confirmed stop survives reconnect even if the host
                    // failed to restore the rate. Never save a moving target.
                    const int base = accepted ? abr.base : initial.kbps;
                    if (request == BitrateRequest::SetBase && accepted) {
                        saveOption(switch_settings::Option::Bitrate, base);
                        session->keepManualRate();
                    }
                    session->setBitrateBase(base, abr.mode);
                }
                resetAdaptiveWindow();
            } else if (!accepted) {
                // Do not repeat an unconfirmed command or keep feeding a
                // controller whose current state is unknown.
                abr.mode = foundation::AbrMode::Off;
                abr.remote = false;
                abr.base = abr.target;
                session->setBitrateBase(session->initialProfile().kbps, abr.mode);
            }
            if ((!feedback || !accepted) && refreshBitrate) refreshBitrate();
            // Only a confirmed user choice affects future games. A failed
            // write leaves the selection active for this session only.
            if (request == BitrateRequest::SelectMode && (accepted || stopped) && !rememberAbrMode())
                return;
            if (!accepted) brls::Application::notify("settings/bitrate_failed"_i18n);
            else if (switchedToLocal) brls::Application::notify("settings/abr_local"_i18n);
            else if (!feedback) brls::Application::notify(adaptiveEnabled()
                ? (abr.remote ? "settings/abr_server"_i18n : "settings/abr_local"_i18n)
                : "settings/bitrate_accepted"_i18n);
        });
    });
}
#endif

std::string StreamingView::buildCompactStatsText() {
    const auto& requested = session->requested_config();
    auto codec = Settings::instance().video_codec();
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    const auto& initial = session->initialProfile();
    if (initial.height) codec = initial.hevc ? H265 : H264;
#endif
    const int requestedCodec = videoFormatMask(codec);

    auto text = fmt::format("{}p{} | {} | {:.1f} Mbps", session->stream_height(),
                            session->stream_fps(),
                            videoFormatName(session->stream_format()),
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                            (abr.target ? abr.target : requested.bitrate) / 1000.0);
    text += " target";
#else
                            requested.bitrate / 1000.0);
#endif

    if (session->stream_height() != requested.height ||
        session->stream_fps() != requested.fps ||
        !(session->stream_format() & requestedCodec)) {
        text += fmt::format(" (requested {}p{} {})", requested.height,
                            requested.fps, videoFormatName(requestedCodec & ~VIDEO_FORMAT_MASK_10BIT));
    }
    return text;
}

std::string StreamingView::buildFrameCounterText() {
    const auto counter = AVFrameHolder::instance().getFrameCounter();
    const uint32_t lost = session->session_stats()->video_decode_stats.network_dropped_frames;
    if (counter.second != frameCounterSecond) {
        frameCounterLost = lost >= frameCounterLostBase ? lost - frameCounterLostBase : lost;
        frameCounterLostBase = lost;
        frameCounterSecond = counter.second;
    }

    auto text = fmt::format("Frames per second: {} shown | {} skipped | {} lost",
                            counter.presented, counter.skipped, frameCounterLost);
    if (counter.latencyMs >= 0) {
        text += fmt::format(" | arrival to draw {:.1f} ms", counter.latencyMs);
    }
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    else {
        text += " | arrival to draw N/A";
    }
#endif
    return text;
}

#ifdef __SWITCH2__
void StreamingView::updateClocks() {
    if (!session->is_active()) {
        clocks->release("stream-end");
        return;
    }

    const auto& config = session->requested_config();
    StreamMode mode;
    mode.width = config.width;
    mode.height = config.height;
    mode.fps = config.fps;
    mode.docked = appletGetOperationMode() == AppletOperationMode_Console;

    const auto profile = Settings::instance().power_profile();
    const bool lower = profile == PowerProfile::BATTERY_SAVER ||
                       (profile == PowerProfile::AUTO && !mode.docked);
    clocks->update(mode, lower, !focused || keyboard != nullptr,
                  AVFrameHolder::instance().getFrameCounter(),
                  session->session_stats()->video_decode_stats.network_dropped_frames);
}
#endif

std::string StreamingView::buildStatsText() {
    auto stats = session->session_stats();

    auto statistics = fmt::format(
                "Estimated host PC frame rate: {:.{}f} FPS\n"
                    "Incoming frame rate from network: {:.{}f} FPS\n"
                    "Decoding frame rate: {:.{}f} FPS\n"
                    "Rendering frame rate: {:.{}f} FPS\n",
                stats->video_decode_stats.current_host_fps, 2,
                stats->video_decode_stats.current_received_fps, 2,
                stats->video_decode_stats.current_decoded_fps, 2,
                stats->video_render_stats.rendered_fps, 2);

    statistics += fmt::format(
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                              "Frames missing at decoder input: {}\n"
#else
                              "Frames dropped by your network connection: {}\n"
#endif
                              "Average receive time: {:.{}f} | {:.{}f} ms\n"
                              "Average decode time: {:.{}f} | {:.{}f} ms\n"
                              "Average decoder delay: {:.{}f} | {:.{}f} ms\n"
                              "Average rendering time: {:.{}f} ms\n",
                              stats->video_decode_stats.network_dropped_frames,
                              stats->video_decode_stats.current_receive_time, 2,
                              stats->video_decode_stats.session_receive_time, 2,
                              stats->video_decode_stats.current_decoding_time, 2,
                              stats->video_decode_stats.session_decoding_time, 2,
                              stats->video_decode_stats.current_decoder_delay, 2,
                              stats->video_decode_stats.session_decoder_delay, 2,
                              stats->video_render_stats.rendering_time, 2);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    const auto sampleUs = LiGetMicroseconds();
    const bool recent = stats->video_decode_stats.recent(sampleUs / 1000);
    // Rendering can continue at 60 Hz with no new decode samples. Keep
    // the cumulative counters, but do not present the last rates as live.
    if (!recent && !stats->video_render_stats.rendered_frames) {
        statistics = fmt::format(
            "Host / incoming / decoding / rendering FPS: N/A (no recent sample)\n"
            "Frames missing at decoder input: {}\n",
            stats->video_decode_stats.network_dropped_frames);
    } else if (!recent) {
        statistics = fmt::format(
            "Host / incoming / decoding FPS: N/A (no recent sample)\n"
            "Rendering frame rate: {:.2f} FPS\n"
            "Frames missing at decoder input: {}\n"
            "Average rendering time: {:.2f} ms\n",
            stats->video_render_stats.rendered_fps,
            stats->video_decode_stats.network_dropped_frames,
            stats->video_render_stats.rendering_time);
    }
#endif

    if (stats->video_render_stats.gpu_timed_frames > 0) {
        statistics += fmt::format("Average GPU render time: {:.{}f} ms\n",
                                  stats->video_render_stats.gpu_rendering_time, 2);
    }

    if (stats->video_render_stats.post_processed_frames > 0) {
        statistics += fmt::format(
            "Average post-processing pass time: {:.{}f} ms (D:{:.{}f} | U:{:.{}f} | S:{:.{}f})\n",
            /* "Post-processed frames: {} / {}\n", */
            stats->video_render_stats.post_processing_time, 2,
            stats->video_render_stats.dithering_time, 2,
            stats->video_render_stats.upscaling_time, 2,
            stats->video_render_stats.sharpening_time, 2
            /*stats->video_render_stats.post_processed_frames, */
            /*stats->video_render_stats.rendered_frames*/);
    }

    statistics += fmt::format("Frames queue underflows | skipped: {} | {}\n"
                              "Queue empty | startup holds: {} | {}\n"
                              "Queue overflow | paced skips: {} | {}\n"
                              "Scheduled frame holds: {}\n"
                              "Frames presented by local clock: {}\n"
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                              "Playout resyncs | estimated source: {} | {}\n"
#else
                              "Playout resyncs | estimated source: {} | {:.2f} FPS\n"
#endif
                              "Max pushes between draws: {}\n"
                              "Frames queue depth | target | capacity: {} | {} | {}",
                              AVFrameHolder::instance().getFakeFrameStat(),
                              AVFrameHolder::instance().getFrameDropStat(),
                              AVFrameHolder::instance().getFrameQueueEmptyStat(),
                              AVFrameHolder::instance().getFrameQueueRebufferHoldStat(),
                              AVFrameHolder::instance().getFrameQueueOverflowDropStat(),
                              AVFrameHolder::instance().getFrameQueuePacingSkipStat(),
                              AVFrameHolder::instance().getFrameQueueScheduledHoldStat(),
                              AVFrameHolder::instance().getFrameQueueLocalClockPacedFrameStat(),
                              AVFrameHolder::instance().getFrameQueuePlayoutResyncStat(),
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                              recent ? fmt::format("{:.2f} FPS", AVFrameHolder::instance().getFrameQueueEstimatedSourceFps()) : "N/A",
#else
                              AVFrameHolder::instance().getFrameQueueEstimatedSourceFps(),
#endif
                              AVFrameHolder::instance().getFrameQueueMaxPushBurstStat(),
                              AVFrameHolder::instance().getFrameQueueSize(),
                              AVFrameHolder::instance().getFrameQueueTargetDepth(),
                              AVFrameHolder::instance().getFrameQueueCapacity());
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    statistics += "\n" + buildCompactStatsText();
    switch_stats::appendDecoderInput(statistics, session->decoderInput.kbps(sampleUs));
    uint32_t rtt = 0, variance = 0;
    if (recent && session->is_active() && LiGetEstimatedRttInfo(&rtt, &variance))
        statistics += fmt::format(" | RTT {} ± {} ms", rtt, variance);
    if (adaptiveEnabled()) {
        const auto bounds = abr.range();
        statistics += fmt::format("\nABR {} | {} | {:.1f} - {:.1f} Mbps | Base {:.1f} Mbps",
            abr.remote ? "Foundation" : "local", foundation::abrName(abr.mode),
            bounds.minimum / 1000., bounds.maximum / 1000., abr.base / 1000.);
    }
    if (foundationMicReady()) {
        const auto state = headset::state();
        statistics += fmt::format("\nTRRS {} | Input peak {:.1f}% | Opus UDP | {} sent | Host selects output",
            state == headset::Live ? "ON" : state == headset::Muted ? "MUTE" : "OFF",
            headset::inputPeak() * 100. / 32768., headset::sentPackets());
    }
    if (foundationFecActive()) {
        const auto counts = foundationFecWindow();
        statistics += fmt::format("\nFEC {} {}% | Missing data before recovery: {}/{}",
            session->automaticFec() ? "auto" : "host", foundationFecPercentage(),
            uint32_t(counts), uint32_t(counts >> 32));
        const int loss = foundationFecSessionLoss();
        if (loss >= 0) statistics += fmt::format(" | Session {:.2f}%", loss / 100.);
        statistics += fmt::format(" | Frame gaps {}", foundationFecFrameGaps());
    }
    // libnx can reserve most available process memory up front. The newlib
    // allocator's in-use count is more useful when comparing reconnects.
    // mallinfo walks free lists under lock. Sample only in the detailed HUD.
    const auto now = std::chrono::steady_clock::now();
    if (memorySample.empty() || now - memorySampleTime >= std::chrono::seconds(5)) {
        constexpr double mib = 1048576.0;
        const auto heap = ::mallinfo();
        u64 used = 0;
        const bool known = R_SUCCEEDED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0));
        memorySample = fmt::format("\nHeap used / arena: {:.2f} / {:.2f} MiB | Process: {}",
                                   heap.uordblks / mib, heap.arena / mib,
                                   known ? fmt::format("{:.1f} MiB", used / mib) : "N/A");
        memorySampleTime = now;
    }
    statistics += memorySample;
    const auto timing = AVFrameHolder::instance().getTiming();
    if (timing.draws.count) {
        auto p95 = [](const switch_stats::Intervals& gaps) {
            if (!gaps.count) return std::string("-");
            const auto value = gaps.p95();
            return value == gaps.overflow ? std::string(">64") : std::to_string(value);
        };
        statistics += fmt::format("\nGaps p95/max ms | Draw {}/{:.1f} | Push {}/{:.1f}"
                                  "\nHolds at depth 0/1/2/3+  {}/{}/{}/{} | Trimmed {}"
                                  "\nDraws >25 ms: {}/{} | After ABR report: {}/{}"
                                  "\nIntervals | Draw {} in {:.3f}s | Push {} in {:.3f}s",
            p95(timing.draws), timing.draws.maxUs / 1000., p95(timing.pushes), timing.pushes.maxUs / 1000.,
            timing.holds[0], timing.holds[1], timing.holds[2], timing.holds[3], timing.trims,
            timing.draws.over25, timing.draws.count, timing.slowAfterReport, timing.reports,
            timing.draws.count, timing.draws.totalNs / 1e9, timing.pushes.count, timing.pushes.totalNs / 1e9);
    }
    const bool active = session->is_active();
    std::optional<int> frameKbps;
    if (active && foundationFecActive())
        frameKbps = foundationFrameKbps(sampleUs);
    switch_stats::appendRtpStats(statistics, active, frameKbps);
#endif
    return statistics;
}

void StreamingView::addKeyboard() {
    if (keyboard)
        return;

    keyboard = new KeyboardView(false);
    keyboardHolder->addView(keyboard);
}

void StreamingView::removeKeyboard() {
    if (!keyboard)
        return;

    keyboard->removeFromSuperView();
    keyboard = nullptr;
    Application::giveFocus(this);
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void StreamingView::finishExit() {
    // Only the user may dismiss the error shown by reportTermination().
    if (terminationReported && !terminated) return;

    // The stream is still drawn under its translucent menu, picker and
    // dialogs. A fading activity stays on the stack until its callback runs.
    // Recheck the stack on each focused frame instead of popping twice or
    // retaining the view across an animation.
    auto* owner = getParentActivity();
    const auto stack = Application::getActivitiesStack();
    if (!owner || std::find(stack.begin(), stack.end(), owner) == stack.end() ||
        owner->isHidden()) return;
    auto* top = stack.back();
    auto* content = top->getContentView();
    if (!content || top->isHidden() || content->alpha.isRunning()) return;
    if (top != owner) {
        if (top->isTranslucent()) Application::popActivity(TransitionAnimation::FADE);
        return;
    }
    if (terminated)
        dismiss();
    else
        reportTermination();
}
#endif

void StreamingView::reportTermination() {
    if (terminationReported)
        return;
    terminationReported = true;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (!terminated && session->reconnectError() != GS_OK) {
        loader->setHidden(true);
        const auto message = session->reconnectError() == GS_TIMEOUT
            ? "error/reconnect_timeout"_i18n : "error/reconnect_failed"_i18n;
        showError(message, [this]() { terminate(false); });
        return;
    }
#endif
    if (session->termination_error() != ML_ERROR_NO_VIDEO_TRAFFIC) {
        terminate(false);
        return;
    }

    showError("error/no_video"_i18n, [this]() { terminate(false); });
}

void StreamingView::terminate(bool terminateApp) {
    if (terminated)
        return;
    terminated = true;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    cancelCommands();
    if (abrChannel) abrChannel->cancelled = true;
    // Only seed a new game with its underlying profile. Host preferences
    // and one-shot network suggestions must never be baked into it.
    const auto profile = launch.profile;
    const bool save = rememberProfile && session->is_active() && !session->is_terminated() &&
                      profile.valid() && !launch.pc.empty() && !launch.temporaryDisplay;
#endif

    MoonlightInputManager::instance().setRumbleEnabled(false);
    session->stop(terminateApp);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (save && !game::profiles().save(launch.pc, app.app_id, profile))
        brls::Application::notify("app_list/save_failed"_i18n);
#else
    bool hasOverlays =
        Application::getActivitiesStack().back() != this->getParentActivity();
    this->dismiss([this, hasOverlays] {
        if (hasOverlays)
            this->dismiss();
    });
#endif
}

void StreamingView::handleInput() {
    if (!this->focused) {
        MoonlightInputManager::instance().dropInput();
        return;
    }

    if (keyboard) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        keyboard->forwardKeys();
#else
        static KeyboardState oldKeyboardState;
        KeyboardState keyboardState = keyboard->getKeyboardState();

        for (int i = 0; i < _VK_KEY_MAX; i++) {
            if (keyboardState.keys[i] != oldKeyboardState.keys[i]) {
                oldKeyboardState.keys[i] = keyboardState.keys[i];
                LiSendKeyboardEvent(
                    keyboard->getKeyCode((KeyboardKeys)i),
                    keyboardState.keys[i] ? KEY_ACTION_DOWN : KEY_ACTION_UP, 0);
            }
        }
#endif

        // Drop input if keyboard overlay presented
//        MoonlightInputManager::instance().dropInput();
    }
//    else {
    MoonlightInputManager::instance().handleInput(keyboard != nullptr);
//    }

#if !defined(PLATFORM_SWITCH) || defined(PLATFORM_SWITCH2)
    // Switch has no iOS home indicator. Cancelling a delayed callback also
    // skips its ASYNC_RELEASE, so don't retain the view for each touch frame.
    if (!Application::currentTouchState.empty()) {
        setBottomBarStatus("2");

        if (bottombarDelayTask != -1)
            cancelDelay(bottombarDelayTask);

        ASYNC_RETAIN
        bottombarDelayTask = delay(3000, [ASYNC_TOKEN]() {
            ASYNC_RELEASE
            setBottomBarStatus("1");
            bottombarDelayTask = -1;
        });
    }
#endif
}

// A combo counts only when one controller holds all of its buttons, so two
// players can't open the overlay by pressing half of it each.
static bool comboHeld(const std::vector<ControllerButton>& buttons) {
    if (buttons.empty())
        return false;

    auto* input = Application::getPlatform()->getInputManager();
    int controllers = std::min<int>(input->getControllersConnectedCount(), GAMEPADS_MAX);
    for (int i = 0; i < controllers; i++) {
        ControllerState controller{};
        input->updateControllerState(&controller, i);

        bool held = true;
        for (auto button : buttons)
            held &= controller.buttons[button];
        if (held)
            return true;
    }
    return false;
}

void StreamingView::handleOverlayCombo() {
    if (!this->focused)
        return;

    KeyComboOptions options = Settings::instance().overlay_options();

    static std::chrono::high_resolution_clock::time_point clock_counter;
    static bool buttonState = false;
    static bool used = false;

    auto duration = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::high_resolution_clock::now() - clock_counter);

    bool buttonsPressed = comboHeld(options.buttons);
    buttonsPressed &= !disconnectComboHeld;

    if (!buttonState && buttonsPressed) {
        buttonState = true;
        clock_counter = std::chrono::high_resolution_clock::now();
    } else if (buttonState && !buttonsPressed) {
        buttonState = false;
        used = false;
    } else if (buttonState && duration.count() >= options.holdTime && !used) {
        used = true;

        auto overlay = new IngameOverlay(this);
        Application::pushActivity(new Activity(overlay));
    }

#ifdef PLATFORM_SWITCH
    static bool oldSystemButtonOverlayPressed = false;
    bool systemButtonOverlayPressed = false;
    if (Settings::instance().get_overlay_system_button() == ButtonOverrideType::HOME)
        systemButtonOverlayPressed |= ((SwitchInputManager*) Application::getPlatform()->getInputManager())->isHomeButtonPressed();

    if (Settings::instance().get_overlay_system_button() == ButtonOverrideType::SCREENSHOT)
        systemButtonOverlayPressed |= ((SwitchInputManager*) Application::getPlatform()->getInputManager())->isScreenshotButtonPressed();
#ifdef __SWITCH2__
    if (Settings::instance().get_overlay_system_button() == ButtonOverrideType::CHAT)
        systemButtonOverlayPressed |= ((SwitchInputManager*) Application::getPlatform()->getInputManager())->isChatButtonPressed();
#endif

    if (oldSystemButtonOverlayPressed != systemButtonOverlayPressed) {
        oldSystemButtonOverlayPressed = systemButtonOverlayPressed;
        if (systemButtonOverlayPressed) {
            auto overlay = new IngameOverlay(this);
            Application::pushActivity(new Activity(overlay));
        }
    }
#endif
}

void StreamingView::handleMouseInputCombo() {
    if (!this->focused)
        return;

    KeyComboOptions options = Settings::instance().mouse_input_options();
    if (options.buttons.empty())
        return;

    static std::chrono::high_resolution_clock::time_point clock_counter;
    static bool buttonState = false;
    static bool used = false;

    auto duration = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::high_resolution_clock::now() - clock_counter);

    bool buttonsPressed = comboHeld(options.buttons);

    if (!buttonState && buttonsPressed) {
        buttonState = true;
        clock_counter = std::chrono::high_resolution_clock::now();
    } else if (buttonState && !buttonsPressed) {
        buttonState = false;
        used = false;
    } else if (buttonState && duration.count() >= options.holdTime && !used) {
        used = true;

        auto overlay = new StreamingInputOverlay(this);
        Application::pushActivity(new Activity(overlay));
    }
}

void StreamingView::handleDisconnectCombo() {
    disconnectComboHeld = false;
    if (!this->focused)
        return;

    KeyComboOptions options = Settings::instance().disconnect_options();
    if (options.buttons.empty())
        return;

    static std::chrono::high_resolution_clock::time_point clock_counter;
    static bool buttonState = false;
    static bool used = false;

    auto duration = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::high_resolution_clock::now() - clock_counter);

    bool buttonsPressed = comboHeld(options.buttons);
    disconnectComboHeld = buttonsPressed;

    if (!buttonState && buttonsPressed) {
        buttonState = true;
        clock_counter = std::chrono::high_resolution_clock::now();
    } else if (buttonState && !buttonsPressed) {
        buttonState = false;
        used = false;
    } else if (buttonState && duration.count() >= options.holdTime && !used) {
        used = true;
        terminate(false);
    }
}

void StreamingView::onLayout() {
    Box::onLayout();
    if (loader)
        loader->layout();

    if (keyboardHolder) {
        keyboardHolder->setWidth(getWidth());
        keyboardHolder->setHeight(getHeight());
    }
}

StreamingView::~StreamingView() {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (collectingTiming) AVFrameHolder::instance().collectTiming(false);
    if (collectingPresented) AVFrameHolder::instance().collectPresented(false);
    cancelWheel();
    MoonlightInputManager::instance().wheelEnabled = false;
    headset::setGainDb(0);
    MoonlightInputManager::instance().setAim({});
    MoonlightInputManager::instance().resetPad();
    cancelCommands();
    if (abrChannel) abrChannel->cancelled = true;
#endif
#ifdef __SWITCH2__
    if (auto* context = Switch2VulkanContext::current())
        context->setFrameDriven(false);
#endif
#ifdef PLATFORM_TVOS
    updatePreferredDisplayMode(false);
#endif

    Application::getPlatform()->disableScreenDimming(false);
    Application::getWindowFocusChangedEvent()->unsubscribe(
        windowFocusSubscription);
    Application::getPlatform()
        ->getInputManager()
        ->getKeyboardKeyStateChanged()
        ->unsubscribe(keysSubscription);
    session->stop(false);
    delete session;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    Settings::instance().finish_host_options();
    MoonlightInputManager::instance().reloadButtonMappingLayout();
    Application::enableDebuggingView(Settings::instance().write_log());
#endif
}
