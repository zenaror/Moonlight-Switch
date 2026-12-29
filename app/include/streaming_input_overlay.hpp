//
//  streaming_input_overlay.hpp
//  Moonlight
//
//  Created by Даниил Виноградов on 25.08.2021.
//

#pragma once

#include "keyboard_view.hpp"
#include "streaming_view.hpp"
#include <borealis.hpp>
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "../src/streaming/switch/OverlayMouseButtons.hpp"
#endif

class StreamingInputOverlay : public brls::Box {
  public:
    StreamingInputOverlay(StreamingView* streamView);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    ~StreamingInputOverlay() override;
    void willAppear(bool resetState = false) override;
    void willDisappear(bool resetState = false) override;
#endif

    void show();

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style style, brls::FrameContext* ctx) override;
    brls::AppletFrame* getAppletFrame() override;
    void onFocusGained() override;
    bool isTranslucent() override { return true; }

  private:
    StreamingView* streamView;
    KeyboardView* keyboard = nullptr;
    bool isKeyboardOpen = false;
    bool hideHints = false;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    game::OverlayMouseButtons mouseButtons;
    brls::Event<bool>::Subscription windowFocusSubscription;
    bool windowFocused = true;
    bool leaving = false;
#endif

    void toggleKeyboard();
    void refreshKeyboard();
    void toggleHintsVisibility();

    void populateHintWithDefaultItems();
    void populateHintWithKeyboardItems();

    BRLS_BIND(brls::Box, inner, "inner");
    BRLS_BIND(brls::Box, hintBar, "hint_bar");
    BRLS_BIND(brls::AppletFrame, applet, "applet");

    std::vector<brls::ActionIdentifier> actionsToFree;
};
