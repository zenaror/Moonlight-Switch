// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "client.h"
#include "errors.h"
#include "../foundation/Commands.hpp"
#include <cstdlib>
#include <optional>

namespace foundation {
using CommandList = std::vector<Command>;

inline bool canReadMenu(const SERVER_DATA& host, int app) {
    return host.foundationCandidate && host.paired && !host.address.empty() &&
           host.httpsPort && app > 0 && host.currentGame == app;
}

inline bool sameMenu(const SERVER_DATA& before, const SERVER_DATA& current, int app) {
    return canReadMenu(before, app) && canReadMenu(current, app) &&
           before.route() == current.route() && before.profileId == current.profileId &&
           before.pinnedKey == current.pinnedKey;
}

// Work on a snapshot. The cache may already refer to a different connection
// when the worker runs. Keep only the commands of one unambiguous app.
inline std::optional<CommandList> readAppMenu(SERVER_DATA host, int app) {
    if (!canReadMenu(host, app)) return {};
    host.serverInfo.address = host.address.c_str();
    PAPP_LIST list = nullptr;
    if (gs_applist(&host, &list) != GS_OK) return {};
    unsigned matches = 0;
    CommandList commands;
    while (list) {
        auto* item = list;
        list = item->next;
        if (item->id == app && ++matches == 1 && item->commands)
            commands = parseCommands(item->commands);
        free(item->commands);
        free(item->name);
        free(item);
    }
    if (matches != 1) return CommandList{};
    return commands;
}
}
