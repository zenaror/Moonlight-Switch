// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Settings.hpp"
#include <borealis.hpp>

// The same picker is available before connecting and inside the stream.
// Index zero really removes the override, even if both layouts look alike.
class HostLayoutCell final : public brls::SelectorCell {
  public:
    explicit HostLayoutCell(const Host& host, std::function<void()> apply = {})
        : host(host) {
        using namespace brls::literals;
        init("host/layout"_i18n, choices(), selectionIndex(), [this, apply](int index) {
            if (!Settings::instance().set_host_layout(this->host, index - 1)) {
                setSelection(selectionIndex(), true);
            } else if (apply) {
                apply();
            }
        });
    }

    void willAppear(bool resetState) override {
        brls::SelectorCell::willAppear(resetState);
        setData(choices());
        setSelection(selectionIndex(), true);
    }

  private:
    const Host host;

    int selectionIndex() const {
        const auto options = Settings::instance().host_options(host);
        return options[switch_settings::Option::Layout].value_or(-1) + 1;
    }

    static std::vector<std::string> choices() {
        using namespace brls::literals;
        auto& settings = Settings::instance();
        std::vector<std::string> names{"", "host/no_swap"_i18n, "host/swap"_i18n};
        const auto& layouts = *settings.get_mapping_laouts();
        for (size_t i = 2; i < layouts.size(); ++i) names.push_back(layouts[i].title);
        names[0] = brls::getStr("host/use_global", names[settings.global_layout() + 1]);
        return names;
    }
};
