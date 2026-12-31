//
//  host_tab.hpp
//  Moonlight
//
//  Created by XITRIX on 26.05.2021.
//

#pragma once

#include <Settings.hpp>
#include <borealis.hpp>
#include <cstdint>
#include <map>

enum HostState { FETCHING, AVAILABLE, UNAVAILABLE, CERT_CHANGED, WRONG_HOST };

class HostTab : public brls::Box {
  public:
    HostTab(const Host& host);
    void reloadHost();

    BRLS_BIND(brls::DetailCell, connect, "connect");
    BRLS_BIND(brls::DetailCell, remove, "remove");
    BRLS_BIND(brls::Header, header, "header");

  private:
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    void setupRoutes();
    void rebuildAddresses();
    void checkNext(size_t index, uint64_t generation);
    void manageAddress(const std::string& address);
    void editAddress(const std::string& original = {});
    void removeAddress(const std::string& address);
    void applyRoutes(Host edited);
    struct RouteRow {
        brls::DetailCell* cell;
        HostState state;
    };
    brls::Box* addressList = nullptr;
    std::map<std::string, RouteRow> rows;
    std::vector<std::string> pending;
    bool checking = false;
#endif
    Host host;
    uint64_t checkGeneration = 0;
    HostState state = HostState::FETCHING;
    uint64_t wakeRequestGeneration = 0;
    uint64_t canceledWakeRequestGeneration = 0;
};
