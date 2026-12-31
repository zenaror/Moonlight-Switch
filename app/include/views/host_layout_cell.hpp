// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Settings.hpp"
#include <borealis.hpp>

// Keep the active global mapping in the full-width picker. In the overlay
// the shorter "Use global" leaves room for the title.
class HostLayoutCell final : public brls::DetailCell {
  public:
    HostLayoutCell(const Host& host, std::function<bool(int)> apply)
        : host(host) {
        using namespace brls::literals;
        setText("host/layout"_i18n);
        detail->setMaxWidth(215);
        detail->setHorizontalAlign(brls::HorizontalAlign::LEFT);
        registerClickAction([this, apply](brls::View*) {
            auto labels = choices();
            labels[0] = brls::getStr("host/use_global", labels[Settings::instance().global_layout() + 1]);
            auto* picker = new brls::Dropdown("host/layout"_i18n, labels, [this, apply](int index) {
                // Index zero removes the override even when both layouts look alike.
                if (index >= 0 && apply(index - 1)) refresh();
            }, selectionIndex());
            brls::Application::pushActivity(new brls::Activity(picker));
            return true;
        });
    }

    void willAppear(bool resetState) override {
        brls::DetailCell::willAppear(resetState);
        refresh();
    }

  private:
    const Host host;

    void refresh() {
        const auto names = choices();
        const auto index = size_t(selectionIndex());
        setDetailText(names[index < names.size() ? index : 0]);
    }

    int selectionIndex() const {
        const auto options = Settings::instance().host_options(host);
        return options[switch_settings::Option::Layout].value_or(-1) + 1;
    }

    static std::vector<std::string> choices() {
        using namespace brls::literals;
        std::vector<std::string> names{"host/restore_action"_i18n, "host/no_swap"_i18n, "host/swap"_i18n};
        const auto& layouts = *Settings::instance().get_mapping_laouts();
        for (size_t i = 2; i < layouts.size(); ++i) names.push_back(layouts[i].title);
        return names;
    }
};
