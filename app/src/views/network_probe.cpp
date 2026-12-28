// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "app_list_view.hpp"
#include "../foundation/NetworkProbe.hpp"
#include "switch/GameProfiles.hpp"
#include <ctime>
#include <fmt/core.h>

namespace {
bool canTest(const SERVER_DATA& data) {
    return data.paired && data.foundationCandidate && data.currentGame == 0;
}

foundation::Endpoint endpointFor(const SERVER_DATA& data) {
    return {data.route(), data.pinnedKey, {}};
}

std::string summary(const foundation::ProbeResult& result) {
    using foundation::ProbeStatus;
    if (result.status == ProbeStatus::Streaming) return "probe/streaming"_i18n;
    if (result.status == ProbeStatus::Limited) return "probe/limited"_i18n;
    if (result.status != ProbeStatus::Complete) return "probe/failed"_i18n;

    auto text = fmt::format(fmt::runtime("probe/result"_i18n),
                            result.mbps, result.responseMs, result.variationMs);
    if (result.startingMbps(10) < .5) return text + "\n\n" + "probe/low"_i18n;
    return text + "\n\n" + "probe/start"_i18n +
           fmt::format("\n720p60   {:.1f} Mbps     1080p60   {:.1f} Mbps",
                       result.startingMbps(10), result.startingMbps(20)) +
           "\n" + "probe/unchanged"_i18n;
}

class ProbeDialog final : public brls::Dialog {
    std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
public:
    ProbeDialog(const foundation::Endpoint& endpoint, const std::string& pc,
                Box* content = new Box(Axis::COLUMN))
        : Dialog(content) {
        auto* label = new Label();
        label->setText("probe/running"_i18n);
        label->setFontSize(23);
        label->setHorizontalAlign(HorizontalAlign::CENTER);
        label->setSingleLine(false);
        content->setPadding(38, 30, 38, 30);
        content->addView(label);
        addButton("common/cancel"_i18n, [] {});

        ASYNC_RETAIN
        brls::async([ASYNC_TOKEN, pc, endpoint, label, stop = cancelled] {
            auto result = foundation::runNetworkProbe(endpoint, *stop);
            brls::sync([ASYNC_TOKEN, pc, route = endpoint.baseUrl, label, result, stop] {
                ASYNC_RELEASE
                if (stop->load()) return;
                if (!pc.empty() && result.status == foundation::ProbeStatus::Complete &&
                    !game::profiles().measured(pc, route, result, std::time(nullptr)))
                    brls::Application::notify("app_list/save_failed"_i18n);
                label->setText(summary(result));
                button1->setText("common/close"_i18n);
            });
        });
    }
    void willDisappear(bool resetState) override {
        cancelled->store(true);
        Dialog::willDisappear(resetState);
    }
    ~ProbeDialog() override { cancelled->store(true); }
};
}

void AppListView::checkNetworkProbe(const SERVER_DATA& data) {
    if (!canTest(data)) return;
    ASYNC_RETAIN
    brls::async([ASYNC_TOKEN, endpoint = endpointFor(data), pc = data.profileId, generation = listGeneration] {
        // Capability metadata only. The download always requires a button press.
        const bool available = foundation::supportsNetworkProbe(endpoint);
        brls::sync([ASYNC_TOKEN, generation, pc, available, route = endpoint.baseUrl] {
            ASYNC_RELEASE
            if (generation != listGeneration) return;
            GameStreamClient::instance().setProbeAvailable(host, pc, route, available);
            if (!available) return;
            probeAction = registerAction("app_list/test_network"_i18n, BUTTON_RB, [this](View*) {
                if (!loading && !currentApp) testNetwork();
                return true;
            });
            Application::getGlobalHintsUpdateEvent()->fire();
        });
    });
}

void AppListView::testNetwork() {
    const auto data = GameStreamClient::instance().server_data(host);
    if (canTest(data) && data.probeAvailable)
        (new ProbeDialog(endpointFor(data), data.profileId))->open();
}
#endif
