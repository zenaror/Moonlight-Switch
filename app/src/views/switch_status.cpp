// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "switch_status.hpp"
#include "main_activity.hpp"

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
}

void placeSwitchStatus(brls::AppletFrame* frame) {
    if (!frame) return;
    auto* footer = frame->getFooter();
    auto* header = frame->getHeader();
    auto* clock = dynamic_cast<brls::Label*>(footer->getView("brls/hints/time"));
    auto* battery = footer->getView("brls/battery");
    auto* wifi = footer->getView("brls/wireless");
    auto* title = dynamic_cast<brls::Label*>(header->getView("brls/applet_frame/title_label"));
    auto* hints = header->getView("brls/applet_frame/hint_box");
    if (!clock || !battery || !wifi || !title || !hints) return;
    auto* status = clock->getParent();
    if (!status || status != battery->getParent() || status != wifi->getParent()) return;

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

void MainActivity::onContentAvailable() {
    placeSwitchStatus(dynamic_cast<brls::AppletFrame*>(getContentView()));
}
#endif
