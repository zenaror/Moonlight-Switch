//
//  streaming_view.hpp
//  Moonlight
//
//  Created by Даниил Виноградов on 27.05.2021.
//

#pragma once

#include "gestures/fingers_gesture_recognizer.hpp"
#include "keyboard_view.hpp"
#include "loading_overlay.hpp"
#include <Settings.hpp>
#include <borealis.hpp>
#include <chrono>
#include <optional>
#include "GameStreamClient.hpp"
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "../src/foundation/Abr.hpp"
#include "../src/streaming/switch/QuickWheel.hpp"
#endif
#include "MoonlightSession.hpp"
#include "two_finger_scroll_recognizer.hpp"
#ifdef __SWITCH2__
#include <memory>

class Switch2Clocks;
#endif

class StreamingView : public brls::Box {
  public:
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    StreamingView(const Host& host, const AppInfo& app, const game::Launch& choice = {});
#else
    StreamingView(const Host& host, const AppInfo& app);
#endif
    ~StreamingView();

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style style, brls::FrameContext* ctx) override;
    void onFocusGained() override;
    void onFocusLost() override;
    void onLayout() override;

    void terminate(bool terminateApp);

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    bool adaptiveEnabled() const { return abr.mode != foundation::AbrMode::Off; }
    const foundation::AbrState& bitrateState() const { return abr; }
    void selectAbrMode(foundation::AbrMode mode);
    void changeBitrateBase(int base);
    std::function<void()> refreshBitrate;
    void checkCommands(std::optional<foundation::Command> confirmed = {});
    void prepareHeadset() { if (session->is_active()) session->prepareHeadset(); }
    bool automaticFec() const { return session->automaticFec(); }
    void reconnectFec(bool automatic);
    void reconnectProfile(int height, int fps);
    void setGain(int db);
    void setTouchMode(int mode);
    void reloadHostTools();
    bool hasHostAbr() const { return game::profiles().hostAbr(foundationHost).has_value(); }
    bool forgetHostAbr() { return !hasHostAbr() || game::profiles().forgetHostAbr(foundationHost); }
    bool canRestoreProfile() const { return session->canRestoreProfile(); }
    int activeHeight() const { return session->stream_height(); }
    int activeFps() const { return session->stream_fps(); }
    uint64_t controlGeneration = 0;
    bool bitratePending = false;
    const vplus::Preferences& tools() const { return preferences; }
    const vplus::Aim& aim() const { return motion; }
    void setTools(const vplus::Preferences& value);
    void setAim(const vplus::Aim& value);
    void setLineVisible(bool visible);
    bool wheelConflict() const;
    void refreshWheel();
#endif
    Host getHost() { return host; }

    AppInfo getApp() { return app; }

  private:
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    void sampleAdaptive();
    std::shared_ptr<std::atomic_bool> commandTask;
    void cancelCommands();
    void sendCommand(const foundation::Endpoint& endpoint, size_t index);
    game::Launch launch;
    std::string foundationHost;
    void prepareProfiles(const SERVER_DATA& server);
    vplus::Preferences preferences;
    vplus::Aim motion;
    vplus::Aim legacyAim;
    void restoreTouchMode();
    void saveOption(switch_settings::Option key, int value);
    struct VideoEdit {
        uint64_t generation;
        switch_settings::Option key; // Count restores both display overrides
        int value;
    };
    std::optional<VideoEdit> pendingVideo;
    void confirmVideo();
    bool collectingPresented = false;
    StreamStatsMode lastStatsMode = StreamStatsMode::OFF;
    void drawLine(NVGcontext* vg, float width, float height);
    vplus::QuickWheel wheel;
    void cancelWheel();
    bool handleWheel();
    void runAction(vplus::Action action);
    void drawWheel(NVGcontext* vg, float width, float height);
    bool rememberProfile = false;
    bool collectingTiming = false;
    bool reconnectLoading = false;
    void updateReconnectIndicator();
    void finishExit();
    void resetAdaptiveWindow();
    enum class BitrateRequest { Feedback, Restore, SetBase, SelectMode };
    bool rememberAbrMode();
    void changeBitrate(foundation::AbrMode mode, int base, BitrateRequest request);
    void submitBitrate(std::function<bool(foundation::AbrChannel&, foundation::AbrState&)> task,
                       BitrateRequest request = BitrateRequest::Feedback);
    foundation::AdaptiveBitrate adaptive;
    foundation::AbrState abr;
    std::shared_ptr<foundation::AbrChannel> abrChannel;
    uint32_t lastReceived = 0, lastLost = 0;
    uint64_t lastPublishedMs = 0;
    std::chrono::steady_clock::time_point nextWindow;
    std::chrono::steady_clock::time_point memorySampleTime{};
    std::string memorySample;
#endif
    Host host;
    AppInfo app;
    MoonlightSession* session = nullptr;
    LoadingOverlay* loader = nullptr;
    Box* keyboardHolder = nullptr;
    KeyboardView* keyboard = nullptr;
    bool blocked = false;
    bool terminated = false;
    bool disconnectComboHeld = false;
    bool terminationReported = false;
    bool tempInputLock = false;
    brls::Event<brls::KeyState>::Subscription keysSubscription;
    int touchScrollCounter = 0;
    size_t bottombarDelayTask = -1;
    bool m_use_hdr = false;
    TwoFingerScrollGestureRecognizer* scrollTouchRecognizer = nullptr;
    brls::Event<bool>::Subscription windowFocusSubscription;
    bool windowFocused = true;

    void onWindowFocusChanged(bool focused);
    void reportTermination();

    std::string buildStatsText();
    std::string buildCompactStatsText();
    std::string buildFrameCounterText();
    uint64_t frameCounterSecond = 0;
    uint32_t frameCounterLostBase = 0;
    uint32_t frameCounterLost = 0;
#ifdef __SWITCH2__
    std::unique_ptr<Switch2Clocks> clocks;
    void updateClocks();
#endif
    std::string statsText;
    std::chrono::steady_clock::time_point statsTextTime{};
    float statsBounds[4] = {0, 0, 0, 0};

    void handleInput();
    void handleOverlayCombo();
    void handleMouseInputCombo();
    void handleDisconnectCombo();
    void addKeyboard();
    void removeKeyboard();
};
