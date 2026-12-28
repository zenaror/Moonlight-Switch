// SPDX-License-Identifier: GPL-3.0-or-later
#include "Displays.hpp"
#include <jansson.h>
#include <memory>

namespace foundation {
static std::string field(json_t* obj, const char* key) {
    const auto* value = json_string_value(json_object_get(obj, key));
    if (!value) return {};
    std::string s(value);
    if (s.size() > 256) return {};
    for (unsigned char c : s) if (c < 32 || c == 127) return {};
    return s;
}

static std::string encode(const std::string& id) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    for (unsigned char c : id) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            result += c;
        else {
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 15];
        }
    }
    return result;
}

std::vector<Display> parseDisplays(const std::string& body) {
    if (body.size() > 32768) return {};
    std::unique_ptr<json_t, decltype(&json_decref)> root(
        json_loadb(body.data(), body.size(), JSON_REJECT_DUPLICATES, nullptr), json_decref);
    if (!root || json_integer_value(json_object_get(root.get(), "status_code")) != 200) return {};
    auto* screens = json_object_get(root.get(), "displays");
    if (!json_is_array(screens)) return {};
    std::vector<Display> out;
    for (size_t i = 0; i < json_array_size(screens) && i < 32; ++i) {
        auto* screen = json_array_get(screens, i);
        auto id = field(screen, "device_id");
        if (id.empty()) id = field(screen, "display_name");
        if (id.empty()) continue;
        auto name = field(screen, "friendly_name");
        out.push_back({std::to_string(i + 1) + ". " + (name.empty() ? id : name),
                       "&useVdd=0&display_name=" + encode(id),
                       bool(json_is_true(json_object_get(screen, "is_primary")))});
    }
    auto* vdd = json_object_get(root.get(), "vdd");
    if (json_integer_value(json_object_get(vdd, "capability_version")) == 1 &&
        field(vdd, "state") == "ready")
        out.push_back({"ZakoDisplay (virtual)", "&useVdd=1"});
    return out;
}
}
