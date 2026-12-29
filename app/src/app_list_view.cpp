//
//  app_list_view.cpp
//  Moonlight
//
//  Created by XITRIX on 26.05.2021.
//

#include "app_list_view.hpp"
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "foundation/Displays.hpp"
#endif
#include "helper.hpp"
#include "main_tabs_view.hpp"

AppListView::AppListView(const Host& host) : host(host) {
    this->inflateFromXMLRes("xml/views/app_list_view.xml");

    auto* label = new brls::Label();
    label->setText(brls::Hint::getKeyIcon(ControllerButton::BUTTON_BACK) +
                   "  " + "app_list/terminate_current_app"_i18n);
    label->setFontSize(24);
    label->setMargins(4, 16, 4, 16);

    Box* holder = new Box();
    holder->addView(label);
    holder->setFocusable(true);
    holder->setCornerRadius(6);
    holder->setMargins(18, 0, 8, 0);
    holder->addGestureRecognizer(new TapGestureRecognizer(holder));

    hintView = holder;
    getAppletFrameItem()->setHintView(hintView);

    container->setHideHighlight(true);
    gridView = new GridView();
    container->addView(gridView);
    loader = new LoadingOverlay(this);

    auto closeCurrentAction = [this, host](View* view) {
        if (currentApp.has_value()) {
            this->terninateApp();
        }
        return true;
    };

    hintView->registerClickAction(closeCurrentAction);
    hintView->registerAction("", brls::ControllerButton::BUTTON_BACK,
                             closeCurrentAction, true);
    registerAction("", brls::ControllerButton::BUTTON_BACK, closeCurrentAction,
                   true);

    // #ifdef __SWITCH__
    //     registerAction("", brls::ControllerButton::BUTTON_LB, [](View* view)
    //     {
    //         appletPerformSystemButtonPressingIfInFocus(AppletSystemButtonType_HomeButtonLongPressing);
    //         return true;
    //     }, true);
    // #endif

    registerAction("app_list/reload_app_list"_i18n, BUTTON_X,
                   [this](View* view) {
                       this->updateAppList();
                       return true;
                   });
    blockInput(true);
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
AppListView::~AppListView() {
    // A pending read or timer skips its callback when the view goes away.
    blockInput(false);
}

void AppListView::offerDisplays() {
    monitorAction = registerAction("app_list/monitor"_i18n, BUTTON_LB, [this](View*) {
        const auto data = GameStreamClient::instance().server_data(this->host);
        if (loading || !data.paired || !data.displaySupport || !data.foundationCandidate) return true;
        foundation::Endpoint endpoint{data.route(), data.pinnedKey, {}};
        blockInput(true);
        ASYNC_RETAIN
        brls::async([ASYNC_TOKEN, endpoint, selected = data.displayQuery, generation = listGeneration] {
            auto screens = foundation::listDisplays(endpoint);
            brls::sync([ASYNC_TOKEN, screens, selected, generation] {
                ASYNC_RELEASE
                if (generation != listGeneration) return;
                blockInput(false);
                if (screens.empty()) {
                    brls::Application::notify("app_list/no_monitor"_i18n);
                    return;
                }
                std::vector<std::string> labels{"app_list/monitor_default"_i18n};
                int current = 0;
                for (const auto& s : screens) {
                    if (s.query == selected) current = int(labels.size());
                    labels.push_back(s.primary ? s.label + " (" + "app_list/primary"_i18n + ")" : s.label);
                }
                auto* dropdown = new Dropdown("app_list/monitor"_i18n, labels,
                    [target = this->host, screens](int index) {
                        if (index < 0 || size_t(index) > screens.size()) return;
                        GameStreamClient::instance().selectDisplay(target,
                            index ? screens[index - 1].query : std::string{});
                    }, current);
                Application::pushActivity(new Activity(dropdown));
            });
        });
        return true;
    });
    Application::getGlobalHintsUpdateEvent()->fire();
}
#endif

void AppListView::blockInput(bool block) {
    if (block && !inputBlocked) {
        inputBlocked = block;
        Application::blockInputs();
    } else if (!block && inputBlocked) {
        inputBlocked = block;
        Application::unblockInputs();
    }
}

void AppListView::terninateApp() {
    if (loading)
        return;

    auto* dialog =
        new Dialog("app_list/terminate_prefix"_i18n + currentApp->name +
                   "app_list/terminate_postfix"_i18n);

    dialog->addButton("common/cancel"_i18n, [] {});

    dialog->addButton("app_list/terminate"_i18n, [this] {
        if (loading)
            return;

        loading = true;
        gridView->clearViews();
        Application::giveFocus(this);
        loader->setHidden(false);
        blockInput(true);

        ASYNC_RETAIN
        GameStreamClient::instance().quit(
            host, [ASYNC_TOKEN](const GSResult<bool>& result) {
                ASYNC_RELEASE

                loading = false;
                loader->setHidden(true);

                if (!result.isSuccess())
                    showError(result.error(), [this] {});

                updateAppList();
            });
    });

    dialog->open();
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void AppListView::refreshAfter(int milliseconds) {
    ASYNC_RETAIN
    brls::delay(milliseconds, [ASYNC_TOKEN] {
        ASYNC_RELEASE
        loading = false;
        updateAppList();
    });
}

bool AppListView::retryCatalogRead(int status) {
    if (!catalogRetry.take(status, GameStreamClient::instance().cachedServer(host)))
        return false;
    // Keep the loader and input block in place. Never repeat a game command.
    refreshAfter(500);
    return true;
}
#endif

void AppListView::updateAppList() {
    if (loading)
        return;

    loading = true;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    ++listGeneration;
    if (probeAction) unregisterAction(probeAction);
    if (monitorAction) unregisterAction(monitorAction);
    probeAction = monitorAction = 0;
    Application::getGlobalHintsUpdateEvent()->fire();
#endif
    gridView->clearViews();
    Application::giveFocus(this);
    loader->setHidden(false);
    currentApp = std::nullopt;
    hintView->setVisibility(Visibility::GONE);
    blockInput(true);

    getAppletFrameItem()->title = host.hostname;
    updateAppletFrameItem();

    ASYNC_RETAIN
    GameStreamClient::instance().connect(
        host, [ASYNC_TOKEN](const GSResult<SERVER_DATA>& result) {
            ASYNC_RELEASE

            if (result.isSuccess()) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                const auto server = result.value();
                if (const int delay = GameStreamClient::instance().quitRefreshDelay(server)) {
                    refreshAfter(delay);
                    return;
                }
                // A new list starts at the server default. Profile reconnects
                // within the same stream keep the chosen display.
                GameStreamClient::instance().selectDisplay(this->host, {});
                if (server.paired && server.foundationCandidate && server.displaySupport) offerDisplays();
                checkNetworkProbe(server);
#endif
                int currentGame = result.value().currentGame;
                Logger::info("HOST_DETAILS: currentGame={}", currentGame);

                ASYNC_RETAIN
                GameStreamClient::instance().applist(
                    host,
                    [ASYNC_TOKEN, currentGame](const GSResult<AppInfoList>& result) {
                        ASYNC_RELEASE

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                        if (!result.isSuccess() && retryCatalogRead(result.code())) return;
                        if (result.isSuccess())
                            catalogRetry.loaded(GameStreamClient::instance().cachedServer(host));
#endif
                        loading = false;
                        loader->setHidden(true);
                        blockInput(false);

                        if (result.isSuccess()) {
                            AppInfoList sortedApps = result.value();
                            std::sort(
                                sortedApps.begin(), sortedApps.end(),
                                [this, currentGame](const AppInfo& l, const AppInfo& r) {
                                    int lScore = 0;
                                    int rScore = 0;

                                    if (l.app_id == currentGame) lScore+=2;
                                    if (Settings::instance().is_favorite(this->host, l.app_id)) lScore+=1;

                                    if (r.app_id == currentGame) rScore+=2;
                                    if (Settings::instance().is_favorite(this->host, r.app_id)) rScore+=1;

                                    return lScore > rScore;
                                });

                            for (const AppInfo& app : sortedApps) {
                                if (app.app_id == currentGame)
                                    setCurrentApp(app);

                                auto* cell =
                                    new AppCell(host, app, currentGame);
                                cell->setFavorite(
                                    Settings::instance().is_favorite(
                                        host, app.app_id));
                                gridView->addView(cell);
                                this->updateFavoriteAction(cell, host, app);
                            }
                            Application::giveFocus(this);
                        } else {
                            showError(result.error(),
                                      [this] { this->dismiss(); });
                        }
                    });
            } else {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                if (retryCatalogRead(result.code())) return;
#endif
                blockInput(false);
                showError(result.error(), [this] { this->dismiss(); });
            }
        });
}

void AppListView::setCurrentApp(const AppInfo& app) {
    this->currentApp = app;
    hintView->setVisibility(Visibility::VISIBLE);
    getAppletFrameItem()->title =
        host.hostname + " - " + "app_list/running"_i18n + " " + app.name;
    updateAppletFrameItem();
}

void AppListView::willAppear(bool resetState) {
    Box::willAppear(resetState);
    Logger::info("HOST_DETAILS: refreshing on appear");
    updateAppList();
}

void AppListView::onLayout() {
    Box::onLayout();

    if (loader)
        loader->layout();
}

void AppListView::updateFavoriteAction(AppCell* cell, Host host, const AppInfo& app) {
    bool isFavorite = Settings::instance().is_favorite(host, app.app_id);
    cell->registerAction(
        isFavorite ? "app_list/unstar"_i18n : "app_list/star"_i18n, BUTTON_Y,
        [this, cell, host, app](View* view) {
            bool isFavorite =
                Settings::instance().is_favorite(host, app.app_id);
            cell->setFavorite(!isFavorite);
            if (isFavorite) {
                Settings::instance().remove_favorite(host, app.app_id);
            } else {
                App thisApp{app.name, app.app_id};
                Settings::instance().add_favorite(host, thisApp);
            }
            MainTabs::getInstanse()->getFavoriteTab()->setRefreshNeeded();
            this->updateFavoriteAction(cell, host, app);
            return true;
        });
    Application::getGlobalHintsUpdateEvent()->fire();
}
