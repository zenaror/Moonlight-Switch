// SPDX-License-Identifier: GPL-3.0-or-later
#include "Commands.hpp"
#include <jansson.h>
#include <memory>
#include <set>

namespace foundation {
static bool validId(const std::string& id) {
    return !id.empty() && id.size() <= 128 &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == std::string::npos;
}

std::vector<Command> parseCommands(const std::string& json) {
    if (json.size() > 16384) return {};
    std::unique_ptr<json_t, decltype(&json_decref)> root(
        json_loadb(json.data(), json.size(), JSON_REJECT_DUPLICATES, nullptr), json_decref);
    if (!json_is_array(root.get()) || json_array_size(root.get()) > 64) return {};
    std::set<std::string> ids;
    std::vector<Command> result;
    for (size_t i = 0; i < json_array_size(root.get()); ++i) {
        auto* entry = json_array_get(root.get(), i);
        const char* id = json_string_value(json_object_get(entry, "id"));
        const char* label = json_string_value(json_object_get(entry, "name"));
        if (!id || !validId(id) || !label || !*label) continue;
        if (!ids.emplace(id).second) return {};
        std::string name(label);
        if (name.size() <= 128 && name.find_first_of("\r\n\t") == std::string::npos)
            result.push_back({id, name});
    }
    return result;
}

std::string commandPath(const std::vector<Command>& list, size_t index) {
    if (index >= list.size() || !validId(list[index].id)) return {};
    return "/supercmd?cmdId=" + list[index].id;
}
}
