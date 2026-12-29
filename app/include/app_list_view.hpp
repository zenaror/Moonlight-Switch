//
//  app_list_view.hpp
//  Moonlight
//
//  Created by Даниил Виноградов on 26.05.2021.
//

#pragma once

#include "app_cell.hpp"
#include "grid_view.hpp"
#include "loading_overlay.hpp"
#include <Settings.hpp>
#include <borealis.hpp>
#include "GameStreamClient.hpp"
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "switch/CatalogRetry.hpp"
#endif

#include <optional>

using namespace brls;

class AppListView : public Box {
  public:
    AppListView(const Host& host);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    ~AppListView() override;
#endif

    void onLayout() override;
    void willAppear(bool resetState) override;

  private:
    Host host;
    View* hintView = nullptr;
    std::optional<AppInfo> currentApp;
    bool loading = false;
    bool inputBlocked = false;
    LoadingOverlay* loader = nullptr;
    void blockInput(bool block);

    GridView* gridView;
    BRLS_BIND(Box, container, "container");

    void setCurrentApp(const AppInfo& app);
    void terninateApp();
    void updateAppList();
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    unsigned listGeneration = 0;
    game::CatalogRetry catalogRetry;
    void refreshAfter(int milliseconds);
    bool retryCatalogRead(int status);
    brls::ActionIdentifier monitorAction = 0, probeAction = 0;
    void offerDisplays();
    void checkNetworkProbe(const SERVER_DATA& data);
    void testNetwork();
#endif
    void updateFavoriteAction(AppCell* cell, Host host, const AppInfo& app);
};
