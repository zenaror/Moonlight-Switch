// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "Host.hpp"
#include <algorithm>
#include <jansson.h>

namespace {
bool digits(const std::string& text) {
    return !text.empty() && text.find_first_not_of("0123456789") == std::string::npos;
}

unsigned decimal(const std::string& text) {
    unsigned number = 0;
    for (char c : text) number = number * 10 + (c - '0');
    return number;
}

void addUnique(std::vector<std::string>& values, const std::string& raw) {
    auto value = Host::normalize_address(raw);
    if (!value.empty() && std::find(values.begin(), values.end(), value) == values.end())
        values.push_back(std::move(value));
}

std::string readAddress(const json_t* value) {
    if (!json_is_string(value)) return {};
    return Host::normalize_address({json_string_value(value), json_string_length(value)});
}
}

// GameStream on Switch currently takes an IPv4 address or a DNS name plus
// optional HTTP port. Treat an explicit default port as the same endpoint.
std::string Host::normalize_address(std::string value) {
    const auto begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    value = value.substr(begin, value.find_last_not_of(" \t\r\n") - begin + 1);
    const auto colon = value.find(':');
    unsigned port = 47989;
    if (colon != std::string::npos) {
        const auto text = value.substr(colon + 1);
        if (text.size() > 5 || !digits(text)) return {};
        port = decimal(text);
        if (!port || port > 65535) return {};
        value.resize(colon);
    }
    if (!value.empty() && value.back() == '.') value.pop_back();
    if (value.empty() || value.size() > 253 || value.back() == '.') return {};
    for (char& c : value) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') &&
            c != '.' && c != '-' && c != '_') return {};
    }
    const bool numeric = value.find_first_not_of("0123456789.") == std::string::npos;
    int labels = 0;
    for (size_t start = 0; start < value.size();) {
        const auto dot = value.find('.', start);
        const auto label = value.substr(start, dot - start);
        if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-') return {};
        if (numeric && (label.size() > 3 || (label.size() > 1 && label.front() == '0') ||
                        decimal(label) > 255)) return {};
        ++labels;
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    if (numeric && labels != 4) return {};
    return port == 47989 ? value : value + ":" + std::to_string(port);
}

std::string Host::mac_key(const std::string& value) {
    std::string key;
    for (char c : value) {
        if (c == ':' || c == '-') continue;
        if (c >= 'A' && c <= 'F') c += 'a' - 'A';
        if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return {};
        key += c;
    }
    if (key.size() != 12 || key == "000000000000") return {};
    return key;
}

std::vector<std::string> Host::saved_addresses() const {
    std::vector<std::string> addresses;
    addUnique(addresses, address);
    addUnique(addresses, remoteAddress);
    for (const auto& extra : extraAddresses) addUnique(addresses, extra);
    return addresses;
}

bool Host::has_address(const std::string& value) const {
    const auto endpoint = normalize_address(value);
    if (endpoint.empty()) return false;
    const auto saved = saved_addresses();
    return std::find(saved.begin(), saved.end(), endpoint) != saved.end();
}

std::vector<std::string> Host::connection_addresses(const std::string& active) const {
    auto addresses = saved_addresses();
    if (!sessionAddress.empty()) {
        if (std::find(addresses.begin(), addresses.end(), sessionAddress) == addresses.end()) return {};
        return {sessionAddress};
    }
    const auto it = std::find(addresses.begin(), addresses.end(), active);
    if (it != addresses.end()) std::rotate(addresses.begin(), it, it + 1);
    return addresses;
}

std::string Host::preferred_address() const {
    const auto candidates = connection_addresses();
    return candidates.empty() ? std::string{} : candidates.front();
}

RouteEdit Host::change_address(std::string oldAddress, const std::string& input) {
    if (!oldAddress.empty()) {
        oldAddress = normalize_address(oldAddress);
        if (oldAddress.empty()) return RouteEdit::Missing;
    }
    const auto next = normalize_address(input);
    if (next.empty()) return RouteEdit::Invalid;
    if (next == oldAddress && has_address(next)) return RouteEdit::Ok;
    if (has_address(next)) return RouteEdit::Duplicate;
    if (oldAddress.empty()) {
        if (address.empty()) address = next;
        else if (remoteAddress.empty()) remoteAddress = next;
        else extraAddresses.push_back(next);
        return RouteEdit::Ok;
    }
    if (!has_address(oldAddress)) return RouteEdit::Missing;
    if (normalize_address(address) == oldAddress) address = next;
    if (normalize_address(remoteAddress) == oldAddress) remoteAddress = next;
    for (auto& extra : extraAddresses)
        if (extra == oldAddress) extra = next;
    return RouteEdit::Ok;
}

RouteEdit Host::remove_address(std::string value) {
    value = normalize_address(value);
    if (!has_address(value)) return RouteEdit::Missing;
    if (saved_addresses().size() < 2) return RouteEdit::Last;
    if (normalize_address(address) == value) address.clear();
    if (normalize_address(remoteAddress) == value) remoteAddress.clear();
    extraAddresses.erase(std::remove(extraAddresses.begin(), extraAddresses.end(), value),
                         extraAddresses.end());
    // Promote an extra to a free legacy slot, including for older NROs.
    if (!extraAddresses.empty() && (address.empty() || remoteAddress.empty())) {
        (address.empty() ? address : remoteAddress) = extraAddresses.front();
        extraAddresses.erase(extraAddresses.begin());
    }
    return RouteEdit::Ok;
}

void Host::merge_addresses(const Host& source) {
    for (const auto& endpoint : source.saved_addresses()) {
        if (has_address(endpoint)) continue;
        if (remoteAddress.empty() && normalize_address(source.remoteAddress) == endpoint)
            remoteAddress = endpoint;
        else
            change_address({}, endpoint);
    }
}

void switch_settings::HostOptions::load(const json_t* host) {
    values = {};
    const auto* object = json_object_get(host, "stream_options");
    for (size_t i = 0; i < count; ++i) {
        const auto* entry = json_object_get(object, specs[i].key);
        if (!json_is_integer(entry)) continue;
        const auto value = json_integer_value(entry);
        if (value < specs[i].min || value > specs[i].max) continue;
        if (Option(i) == Option::Fingers && value != -1 && value < 3) continue;
        if (Option(i) == Option::Upscaling && value == 1) continue; // MetalFX
        values[i] = static_cast<int>(value);
    }
}

bool switch_settings::HostOptions::save(json_t* host) const {
    json_t* object = nullptr;
    for (size_t i = 0; i < count; ++i) {
        if (!values[i]) continue;
        if (!object) {
            if (json_object_set_new(host, "stream_options", json_object()) != 0) return false;
            object = json_object_get(host, "stream_options");
        }
        if (json_object_set_new(object, specs[i].key, json_integer(*values[i])) != 0)
            return false;
    }
    return true;
}

void Host::load_routes(const json_t* object) {
    extraAddresses.clear();
    const auto* extras = json_object_get(object, "extra_addresses");
    for (size_t i = 0; i < json_array_size(extras); ++i) {
        const auto endpoint = readAddress(json_array_get(extras, i));
        if (!endpoint.empty() && !has_address(endpoint)) extraAddresses.push_back(endpoint);
    }
    sessionAddress.clear();
}

bool Host::save_routes(json_t* object) const {
    if (!extraAddresses.empty()) {
        if (json_object_set_new(object, "extra_addresses", json_array()) != 0) return false;
        auto* extras = json_object_get(object, "extra_addresses");
        for (const auto& extra : extraAddresses)
            if (json_array_append_new(extras, json_string(extra.c_str())) != 0) return false;
    }
    return true;
}
#endif
