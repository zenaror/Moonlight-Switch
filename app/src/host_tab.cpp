//
//  host_tab.cpp
//  Moonlight
//
//  Created by XITRIX on 26.05.2021.
//

#include "host_tab.hpp"
#include "GameStreamClient.hpp"
#include "app_list_view.hpp"
#include "helper.hpp"
#include "main_tabs_view.hpp"
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "views/host_layout_cell.hpp"
#endif
#include <algorithm>

using namespace brls::literals;

namespace {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
std::string endpointLabel(const std::string& address) {
    return address.find(':') == std::string::npos ? address + ":47989" : address;
}
#else
std::string host_subtitle(const Host& host) {
    std::string subtitle = host.address;
    if (!host.remoteAddress.empty() && host.remoteAddress != host.address) {
        subtitle = subtitle.empty() ? host.remoteAddress
                                    : subtitle + " | " + host.remoteAddress;
    }
    return subtitle;
}
#endif

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
std::string server_name(const SERVER_DATA& server) {
    switch (server.software) {
        case SERVER_DATA::Software::Prospero: return "ProsperoSunshine (PS5)";
        case SERVER_DATA::Software::Foundation: return "Foundation Sunshine";
        case SERVER_DATA::Software::Compatible: return "host/compatible"_i18n;
        case SERVER_DATA::Software::Sunshine: return "Sunshine";
        default: return "GameStream";
    }
}
#endif
}

HostTab::HostTab(const Host& host) : host(host) {
    // Inflate the tab from the XML file
    this->inflateFromXMLRes("xml/tabs/host.xml");

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    setupRoutes();
    remove->setText("host/delete"_i18n);
#else
    remove->setText("common/remove"_i18n);
#endif
    remove->title->setTextColor(RGB(229, 57, 53));

    reloadHost();

    registerAction("host/rename"_i18n, ControllerButton::BUTTON_START,
                   [this](View* view) {
                       std::string title = this->host.hostname;
                       Application::getPlatform()->getImeManager()->openForText(
                               [this](const std::string& text) {
                                   Host renamed = this->host;
                                   renamed.hostname = text;
                                   if (!text.empty() && Settings::instance().add_host(renamed))
                                       MainTabs::getInstanse()->refillTabs();
                               },
                               "host/rename_title"_i18n, "", 60, title, 0);

                       return true;
                   });

    connect->registerClickAction([this](View* view) {
        switch (state) {
        case AVAILABLE:
            this->present(new AppListView(this->host));
            break;
        case UNAVAILABLE:
            if (!GameStreamClient::can_wake_up_host(this->host)) {
                reloadHost();
            } else {
                const auto wakeRequestId = ++this->wakeRequestGeneration;
                this->canceledWakeRequestGeneration = 0;

                Dialog* loader =
                    createLoadingDialog("host/wake_up_message"_i18n,
                                        [this, wakeRequestId] {
                                            if (this->wakeRequestGeneration ==
                                                wakeRequestId) {
                                                this->canceledWakeRequestGeneration =
                                                    wakeRequestId;
                                            }
                                        });
                loader->open();

                ASYNC_RETAIN
                GameStreamClient::wake_up_host(
                    this->host,
                    [ASYNC_TOKEN, loader, wakeRequestId](
                        const GSResult<bool>& result) {
                        ASYNC_RELEASE

                        if (wakeRequestId != this->wakeRequestGeneration) {
                            return;
                        }

                        if (this->canceledWakeRequestGeneration ==
                            wakeRequestId) {
                            return;
                        }

                        loader->close([this, result, wakeRequestId] {
                            if (wakeRequestId != this->wakeRequestGeneration) {
                                return;
                            }

                            if (result.isSuccess()) {
                                reloadHost();
                            } else {
                                showError("host/wake_up_error"_i18n);
                            }
                        });
                    });
            }
            break;
        case WRONG_HOST:
            showError("host/wrong_host"_i18n);
            break;
        case CERT_CHANGED:
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            showError("host/address_mismatch"_i18n);
#else
            showError("host/cert_changed"_i18n);
#endif
            break;
        case FETCHING:
            break;
        }
        return true;
    });

    remove->registerClickAction([this](View*) {
        const auto selected = this->host;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        auto* dialog = new Dialog(brls::getStr("host/delete_message", selected.hostname));
#else
        auto* dialog = new Dialog("host/remove_message"_i18n);
#endif
        dialog->addButton("common/cancel"_i18n, [] {});
        dialog->addButton("common/remove"_i18n, [selected] {
            if (!Settings::instance().remove_host(selected)) return;
            GameStreamClient::instance().forget_routes(selected);
            auto* tabs = MainTabs::getInstanse();
            tabs->getFavoriteTab()->setRefreshNeeded();
            tabs->refillTabs(false);
        });
        dialog->open();

        return true;
    });
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void HostTab::setupRoutes() {
    auto* button = getView("connect");
    auto* box = button->getParent();
    auto& children = box->getChildren();
    const auto start = std::find(children.begin(), children.end(), button) - children.begin();

    auto* add = new brls::DetailCell();
    add->setId("add_address");
    add->setText("host/add_address"_i18n);
    add->registerClickAction([this](View*) {
        editAddress();
        return true;
    });
    box->addView(add, start);
    // Keep the primary action focused. One press up adds a new address.
    box->setDefaultFocusedIndex(start + 1);

    auto* title = new brls::Header();
    title->setTitle("host/addresses"_i18n);
    title->setMarginTop(24);
    box->addView(title, start + 2);
    addressList = new brls::Box(brls::Axis::COLUMN);
    addressList->setAlignItems(brls::AlignItems::STRETCH);
    box->addView(addressList, start + 3);
    auto* manage = new brls::DetailCell();
    manage->setId("manage_addresses");
    manage->setText("host/manage_addresses"_i18n);
    manage->registerClickAction([this](View*) {
        const auto entries = host.saved_addresses();
        if (entries.empty()) editAddress();
        else if (entries.size() == 1) manageAddress(entries.front());
        else {
            std::vector<std::string> labels;
            for (const auto& endpoint : entries) labels.push_back(endpointLabel(endpoint));
            auto* dropdown = new brls::Dropdown("host/manage_addresses"_i18n, labels, [](int) {}, 0,
                [this, entries](int index) {
                    if (index >= 0 && size_t(index) < entries.size()) manageAddress(entries[index]);
                });
            Application::pushActivity(new Activity(dropdown));
        }
        return true;
    });
    box->addView(manage, start + 4);
    box->addView(new HostLayoutCell(host), start + 5);
    registerAction("host/check_again"_i18n, ControllerButton::BUTTON_X, [this](View*) {
        if (!checking) reloadHost();
        return true;
    });
    rebuildAddresses();
}

void HostTab::rebuildAddresses() {
    for (auto* cell : addressList->getChildren())
        if (cell->isFocused()) Application::giveFocus(connect.getView());
    addressList->clearViews();
    rows.clear();
    for (const auto& address : host.saved_addresses()) {
        auto* cell = new brls::DetailCell();
        cell->setText(endpointLabel(address));
        cell->registerClickAction([this, address](View*) {
            const auto status = rows.at(address).state;
            if (status == AVAILABLE) {
                Host selected = host;
                selected.sessionAddress = address;
                this->present(new AppListView(selected));
            } else if (status == CERT_CHANGED) showError("host/address_mismatch"_i18n);
            else if (status == WRONG_HOST) showError("host/wrong_host"_i18n);
            else if (status == UNAVAILABLE && !checking) reloadHost();
            return true;
        });
        cell->registerAction("common/edit"_i18n, ControllerButton::BUTTON_Y, [this, address](View*) {
            manageAddress(address);
            return true;
        });
        addressList->addView(cell);
        rows.emplace(address, RouteRow{cell, FETCHING});
    }
}

void HostTab::checkNext(size_t index, uint64_t generation) {
    if (index >= pending.size()) {
        checking = false;
        if (state == AVAILABLE) return;
        state = UNAVAILABLE;
        for (const auto& entry : rows) {
            if (entry.second.state == CERT_CHANGED) { state = CERT_CHANGED; break; }
            if (entry.second.state == WRONG_HOST) state = WRONG_HOST;
        }
        header->setTitle(state == UNAVAILABLE ? "host/offline"_i18n : "host/not_verified"_i18n);
        header->setSubtitle("");
        if (state == UNAVAILABLE)
            connect->setText(GameStreamClient::can_wake_up_host(host)
                ? "host/wake_up"_i18n : "host/check_again"_i18n);
        else connect->setText("host/check_address"_i18n);
        connect->setDetailText("");
        return;
    }
    const auto address = pending[index];
    ASYNC_RETAIN
    GameStreamClient::instance().check_route(host, address,
        [ASYNC_TOKEN, generation, address, index](const GSResult<SERVER_DATA>& result) {
            ASYNC_RELEASE
            if (generation != checkGeneration) return;
            auto& row = rows.at(address);
            if (result.isSuccess()) {
                row.state = AVAILABLE;
                row.cell->setDetailText("host/available"_i18n);
                if (state != AVAILABLE) {
                    GameStreamClient::instance().remember_route(host, address);
                    state = AVAILABLE;
                    header->setTitle("host/ready"_i18n + " · " + server_name(result.value()));
                    header->setSubtitle(endpointLabel(address));
                    connect->setText("host/connect"_i18n);
                    connect->setDetailText("host/automatic"_i18n);
                }
            } else {
                row.state = result.code() == GS_CERT_MISMATCH ? CERT_CHANGED :
                            result.code() == GS_WRONG_STATE ? WRONG_HOST : UNAVAILABLE;
                row.cell->setDetailText(row.state == UNAVAILABLE ? "host/offline"_i18n : "host/not_verified"_i18n);
            }
            checkNext(index + 1, generation);
        });
}

void HostTab::manageAddress(const std::string& address) {
    auto* dialog = new Dialog(endpointLabel(address));
    dialog->addButton("common/cancel"_i18n, [] {});
    dialog->addButton("common/edit"_i18n, [this, address] { editAddress(address); });
    dialog->addButton("common/remove"_i18n, [this, address] { removeAddress(address); });
    dialog->open();
}

void HostTab::editAddress(const std::string& original) {
    Application::getPlatform()->getImeManager()->openForText(
        [this, original](const std::string& text) {
            auto edited = host;
            const auto result = edited.change_address(original, text);
            if (result == RouteEdit::Duplicate) return showError("host/duplicate_address"_i18n);
            if (result != RouteEdit::Ok) return showError("host/invalid_address"_i18n);
            if (original == Host::normalize_address(text)) return;
            applyRoutes(std::move(edited));
        }, original.empty() ? "host/add_address"_i18n : "host/edit_address"_i18n,
        "host/address_hint"_i18n, 255, original, 0);
}

void HostTab::removeAddress(const std::string& address) {
    auto edited = host;
    if (edited.remove_address(address) != RouteEdit::Ok)
        return showError("host/last_address"_i18n);
    auto message = brls::getStr("host/remove_address", address, host.hostname);
    auto* dialog = new Dialog(message);
    dialog->addButton("common/cancel"_i18n, [] {});
    dialog->addButton("common/remove"_i18n, [this, edited] { applyRoutes(edited); });
    dialog->open();
}

void HostTab::applyRoutes(Host edited) {
    auto& settings = Settings::instance();
    for (const auto& other : settings.hosts()) {
        if (hosts_match(host, other)) continue;
        for (const auto& endpoint : edited.saved_addresses()) {
            if (!host.has_address(endpoint) && other.has_address(endpoint))
                return showError(brls::getStr("host/address_in_use", other.hostname));
        }
    }
    if (!settings.update_routes(host, edited)) return;
    GameStreamClient::instance().forget_routes(host);
    host = std::move(edited);
    MainTabs::getInstanse()->getFavoriteTab()->setRefreshNeeded();
    rebuildAddresses();
    Application::notify("host/routes_saved"_i18n);
    reloadHost();
}
#endif

void HostTab::reloadHost() {
    const auto generation = ++checkGeneration;
    state = FETCHING;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    checking = true;
    for (auto& entry : rows) {
        entry.second.state = FETCHING;
        entry.second.cell->setDetailText("host/fetching"_i18n);
    }
    header->setTitle("host/fetching"_i18n);
    header->setSubtitle("");
    connect->setText("host/connect"_i18n);
    connect->setDetailText("host/automatic"_i18n);
    pending = host.connection_addresses(GameStreamClient::instance().active_address(host));
    checkNext(0, generation);
#else
    header->setTitle("host/status"_i18n + ": " + "host/fetching"_i18n);
    header->setSubtitle(host_subtitle(host));
    connect->setText("host/wait"_i18n);

    ASYNC_RETAIN
    GameStreamClient::instance().connect(
        host, [ASYNC_TOKEN, generation](const GSResult<SERVER_DATA>& result) {
            ASYNC_RELEASE
            if (generation != checkGeneration || result.code() == GS_CANCELLED) return;

            if (result.isSuccess()) {
                const auto connectedAddress =
                    GameStreamClient::instance().active_address(this->host);
                header->setTitle("host/status"_i18n + ": " + "host/ready"_i18n);
                header->setSubtitle(connectedAddress.empty()
                                        ? host_subtitle(this->host)
                                        : connectedAddress);
                connect->setText("host/connect"_i18n);
                state = AVAILABLE;
            } else if (result.code() == GS_CERT_MISMATCH) {
                header->setTitle("host/status"_i18n + ": " +
                                 "host/unable"_i18n);
                connect->setText("host/connect"_i18n);
                state = CERT_CHANGED;
            } else {
                header->setTitle("host/status"_i18n + ": " +
                                 "host/unable"_i18n);
                connect->setText(GameStreamClient::can_wake_up_host(this->host)
                    ? "host/wake_up"_i18n : "add_host/search_refresh"_i18n);
                state = UNAVAILABLE;
            }
        });
#endif
}
