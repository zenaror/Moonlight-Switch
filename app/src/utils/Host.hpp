#pragma once

#include "../switch/HostOptions.hpp"
#include <string>
#include <vector>

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
enum class RouteEdit { Ok, Invalid, Duplicate, Last, Missing };
#endif

struct App {
    std::string name;
    int app_id;
};

struct Host {
    std::string address;
    std::string remoteAddress;
    std::string hostname;
    std::string mac;
    std::string serverCert;
    std::vector<App> favorites;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // address and remoteAddress remain readable by older clients. A manual
    // selection lives only on the copy passed to a single app list.
    std::vector<std::string> extraAddresses;
    std::string sessionAddress;
    switch_settings::HostOptions options;
    static std::string normalize_address(std::string value);
    static std::string mac_key(const std::string& value);
    static bool usable_mac(const std::string& value) { return !mac_key(value).empty(); }
    [[nodiscard]] std::vector<std::string> saved_addresses() const;
    [[nodiscard]] std::vector<std::string> connection_addresses(const std::string& active = {}) const;
    [[nodiscard]] std::string preferred_address() const;
    [[nodiscard]] bool has_address(const std::string& value) const;
    RouteEdit change_address(std::string oldAddress, const std::string& input);
    RouteEdit remove_address(std::string value);
    void merge_addresses(const Host& source);
    void load_routes(const json_t* object);
    [[nodiscard]] bool save_routes(json_t* object) const;
#else
    [[nodiscard]] std::vector<std::string> connection_addresses() const {
        std::vector<std::string> addresses;
        if (!address.empty())
            addresses.push_back(address);
        if (!remoteAddress.empty() && remoteAddress != address)
            addresses.push_back(remoteAddress);
        return addresses;
    }

    [[nodiscard]] std::string preferred_address() const {
        return !address.empty() ? address : remoteAddress;
    }

    [[nodiscard]] bool has_address(const std::string& value) const {
        return !value.empty() &&
               (address == value || remoteAddress == value);
    }
#endif
};

inline bool hosts_match(const Host& lhs, const Host& rhs) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (!lhs.serverCert.empty() && !rhs.serverCert.empty())
        return lhs.serverCert == rhs.serverCert;
    const auto a = Host::mac_key(lhs.mac), b = Host::mac_key(rhs.mac);
    if (!a.empty() && !b.empty()) return a == b;
    for (const auto& address : lhs.saved_addresses()) {
#else
    if (!lhs.mac.empty() && !rhs.mac.empty())
        return lhs.mac == rhs.mac;
    for (const auto& address : lhs.connection_addresses()) {
#endif
        if (rhs.has_address(address))
            return true;
    }

    return false;
}
