// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "switch_status.hpp"
#include <borealis.hpp>

namespace {
// BottomBar resolves its clock by ID on the first draw. Keep its existing
// updates (including the optional FPS suffix), without a second timer.
class ClockRelay final : public brls::Label {
    brls::Label& clock;

public:
    explicit ClockRelay(brls::Label& target) : clock(target) {
        setId("brls/hints/time");
        setVisibility(brls::Visibility::GONE);
    }

    void setText(const std::string& text) override {
        auto display = text;
        if (text.size() >= 8 && text[2] == ':' && text[5] == ':')
            display.erase(5, 3);
        if (display != clock.getFullText()) clock.setText(display);
    }
};
class SwitchFooter final : public brls::BottomBar {
    bool placed = false;
    void placeStatus();

public:
    void willAppear(bool resetState) override {
        if (!placed && getParent()) {
            placed = true;
            placeStatus();
        }
        brls::BottomBar::willAppear(resetState);
    }
};

void SwitchFooter::placeStatus() {
    auto* clock = dynamic_cast<brls::Label*>(getView("brls/hints/time"));
    if (!clock || !clock->getParent()) return;
    auto* status = clock->getParent();
    if (dynamic_cast<brls::Dropdown*>(getParent())) {
        // The frame behind the translucent picker already shows the status.
        status->setVisibility(brls::Visibility::GONE);
        return;
    }
    auto* frame = dynamic_cast<brls::AppletFrame*>(getParent());
    if (!frame) return;
    auto* header = frame->getHeader();
    auto* battery = getView("brls/battery");
    auto* wifi = getView("brls/wireless");
    auto* title = dynamic_cast<brls::Label*>(header->getView("brls/applet_frame/title_label"));
    auto* hints = header->getView("brls/applet_frame/hint_box");
    if (!battery || !wifi || !title || !hints) return;
    if (status != battery->getParent() || status != wifi->getParent()) return;

    // Keep the original widgets and their platform visibility settings.
    auto* row = status->getParent();
    row->removeView(status, false);
    row->addView(new ClockRelay(*clock));
    clock->setId("switch/header_time");
    clock->setSingleLine(true);
    clock->setFontSize(23);
    status->removeView(clock, false);
    status->removeView(battery, false);
    status->addView(clock, 0);
    status->addView(battery);
    wifi->setMargins(0, 17, 3, 17);
    battery->setMargins(0, 0, 3, 0);
    status->setMargins(0, 0, 0, 24);
    status->setShrink(0);
    title->setSingleLine(true);
    title->getParent()->setGrow(1);
    title->getParent()->setShrink(1);
    hints->setShrink(0);
    header->addView(status);
}

}

void registerSwitchStatus() {
    brls::Application::registerXMLView("brls:BottomBar", [] { return new SwitchFooter(); });
}
#endif
