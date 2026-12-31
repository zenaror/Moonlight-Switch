// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "game_profile.hpp"
#include "../streaming/switch/StreamPreferences.hpp"
#include <ctime>
#include <fmt/core.h>

namespace game {
Profiles& profiles() {
    static Profiles store(Settings::instance().working_dir());
    return store;
}

Profile defaults() {
    const auto& settings = Settings::instance();
    if (settings.video_codec() != H264 && settings.video_codec() != H265) return {};
    return {settings.resolution(), settings.resolution() == -1 ? settings.native_resolution_scale() : 100, settings.fps(),
            settings.bitrate(), settings.video_codec() == H265};
}

namespace {
std::string description(const Profile& p) {
    const std::string modes[] = {"settings/abr_off"_i18n, "settings/abr_balanced"_i18n,
                                 "settings/abr_quality"_i18n, "settings/abr_latency"_i18n};
    const auto resolution = p.height < 0 ? fmt::format("{} {}%", "settings/resolution_native"_i18n, p.scale)
                                         : fmt::format("{}p", p.height);
    return fmt::format("{}\n{}   {} FPS   {}   {:.1f} Mbps\nABR   {}\nFEC   {}",
                       "app_list/last"_i18n, resolution, p.fps, p.hevc ? "HEVC" : "H.264",
                       p.kbps / 1000., modes[int(p.mode)],
                       p.automaticFec ? "settings/fec_auto"_i18n : "settings/fec_host"_i18n);
}

Profile preview(const Host& host, const SERVER_DATA& server, Profile profile) {
    if (const auto mode = profiles().hostAbr(server.profileId)) profile.mode = *mode;
    return switch_settings::hostVideo(Settings::instance().host_options(host), profile,
        Application::windowHeight, server.abrCapabilities.hostLimit);
}

void prepare(const Host& host, const Start& start, const Profile& originalProfile,
             const std::string& expectedPC = {}) {
    const auto* server = GameStreamClient::instance().cachedServer(host);
    if (!server || !server->foundationCandidate || !server->paired || server->currentGame != 0 ||
        server->profileId.empty() || !originalProfile.valid() ||
        (!expectedPC.empty() && expectedPC != server->profileId)) {
        start({});
        return;
    }
    Launch choice{server->profileId, server->route(), originalProfile};
    const auto profile = preview(host, *server, originalProfile);
    const int suggestion = server->probeAvailable ? profiles().suggestion(choice.pc, choice.endpoint,
        profile.displayHeight(Application::windowHeight), profile.kbps, std::time(nullptr)) : 0;
    if (!suggestion) {
        start(choice);
        return;
    }
    const Launch original = choice;
    choice.suggestedKbps = suggestion;
    const int display = Application::windowHeight;
    auto candidate = choice;
    candidate.profile = profile;
    const auto option = candidate.alternative(display);
    auto message = fmt::format(fmt::runtime("probe/warning"_i18n),
                               profile.kbps / 1000., suggestion / 1000.);
    if (option)
        message += fmt::format(fmt::runtime("probe/profile_description"_i18n),
                               option->height, option->fps, option->kbps / 1000.);
    auto* warning = new Dialog(message);
    warning->addButton("probe/continue"_i18n, [start, original] { start(original); });
    warning->addButton("probe/use"_i18n, [start, choice] { start(choice); });
    if (option) {
        choice.temporaryDisplay = display;
        warning->addButton("probe/profile_once"_i18n, [start, choice] { start(choice); });
    }
    warning->open();
}
}

void addActions(AppCell& cell, const std::shared_ptr<const Host>& host, int app, int currentApp,
                const Start& start) {
    cell.registerClickAction([host, start](View*) {
        prepare(*host, start, defaults());
        return true;
    });
    if (currentApp) return;
    const auto* server = GameStreamClient::instance().cachedServer(*host);
    if (!server || server->profileId.empty() || server->currentGame != 0) return;
    const auto pc = server->profileId;
    if (!profiles().find(pc, app)) return;

    // Show saved profiles before the player focuses a game. Keep the
    // footer shortcut too, since Borealis makes it a touch target.
    auto* badge = new Label();
    badge->setId("profile_shortcut");
    badge->detach();
    badge->setDetachedPosition(7, 8);
    badge->setDimensions(94, 28);
    badge->setBackgroundColor(nvgRGBA(0, 0, 0, 204));
    badge->setCornerRadius(7);
    badge->setFontSize(16);
    badge->setTextColor(nvgRGB(255, 255, 255));
    badge->setHorizontalAlign(HorizontalAlign::CENTER);
    badge->setVerticalAlign(VerticalAlign::CENTER);
    badge->setText(Hint::getKeyIcon(BUTTON_RT) + "  " + "app_list/profile"_i18n);
    cell.addView(badge);
    cell.registerAction("app_list/profile"_i18n, BUTTON_RT, [pc, app, host, start, view = &cell](View*) {
        auto saved = profiles().find(pc, app);
        if (!saved) return true;
        const auto* current = GameStreamClient::instance().cachedServer(*host);
        if (!current || current->profileId != pc) return true;
        auto* dialog = new Dialog(description(preview(*host, *current, *saved)));
        dialog->addButton("app_list/use_last"_i18n, [pc, host, start, saved] {
            prepare(*host, start, *saved, pc);
        });
        dialog->addButton("app_list/forget"_i18n, [pc, app, view] {
            if (profiles().forget(pc, app)) {
                if (Application::getCurrentFocus() == view) {
                    view->setActionAvailable(BUTTON_RT, false);
                    if (auto* hint = view->getView("profile_shortcut"))
                        hint->setVisibility(Visibility::GONE);
                }
                Application::notify("app_list/forgotten"_i18n);
            } else Application::notify("app_list/save_failed"_i18n);
        });
        dialog->open();
        return true;
    });
}
}
#endif
