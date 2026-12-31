//
//  main_tabs_view.cpp
//  Moonlight
//
//  Created by XITRIX on 26.05.2021.
//

#include "main_tabs_view.hpp"
#include "Settings.hpp"
#include "about_tab.hpp"
#include "add_host_tab.hpp"
#include "host_tab.hpp"
#include "settings_tab.hpp"

MainTabs::MainTabs() {
    favoriteTab = new FavoriteTab();
    favoriteTab->ptrLock();

    MainTabs::instanse = this;
    refillTabs();
    lastHasAnyFavorites = Settings::instance().has_any_favorite();
}

void MainTabs::willAppear(bool resetState) {
    Box::willAppear(resetState);
    updateFavoritesIfNeeded();
    favoriteTab->refreshIfNeeded();
}

void MainTabs::updateFavoritesIfNeeded() {
    if (lastHasAnyFavorites != Settings::instance().has_any_favorite()) {
        refillTabs(false);
    }
}

void MainTabs::refillTabs(bool keepFocus) {
    int newFocus = 0;

    if (keepFocus) {
        for (int i = 0; i < this->sidebar->getItemsSize(); i++) {
            auto item = dynamic_cast<SidebarItem*>(this->sidebar->getItem(i));
            if (item && item->isActive())
                newFocus = i;
        }
    }

    clearTabs();

    bool hasAnyFavorite = Settings::instance().has_any_favorite();
    if (hasAnyFavorite) {
        addTab("tabs/favorites"_i18n, [this] {
            favoriteTab->refreshIfNeeded();
            return favoriteTab;
        });
        addSeparator();
    }
    lastHasAnyFavorites = hasAnyFavorite;

    auto hosts = Settings::instance().hosts();
    for (size_t i = 0; i < hosts.size(); ++i) {
        // Host tabs are rebuilt on focus. Read any route changes made since
        // this sidebar was constructed, including a switch back to Auto.
        addTab(hosts[i].hostname, [i] {
            const auto current = Settings::instance().hosts();
            return i < current.size() ? new HostTab(current[i]) : nullptr;
        });
    }
    if (!hosts.empty())
        addSeparator();

    addTab("tabs/add_host"_i18n, AddHostTab::create);
    addTab("tabs/settings"_i18n, SettingsTab::create);
    addSeparator();
    addTab("tabs/about"_i18n, AboutTab::create);
    sidebar->setContentOffsetY(-40, false);
    focusTab(newFocus);
}

View* MainTabs::create() { return new MainTabs(); }
