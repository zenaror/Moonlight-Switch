// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../libgamestream/client.h"
#include <chrono>

namespace game {
// Foundation acknowledges /cancel before it finishes stopping the app.
// Only poll /serverinfo, and only for the exact game we asked it to stop.
// All calls run on the UI thread, including the completion callback.
class QuitRefresh {
    using Clock = std::chrono::steady_clock;
    Clock::time_point deadline{};
    std::string pc, route;
    int app = 0;
    unsigned generation = 0, attempts = 0;

public:
    unsigned begin(const SERVER_DATA& server, Clock::time_point now = Clock::now()) {
        app = 0;
        if (server.paired && server.foundationCandidate && server.currentGame > 0 &&
            !server.profileId.empty()) {
            pc = server.profileId;
            route = server.route();
            app = server.currentGame;
            attempts = 0;
            deadline = now + std::chrono::seconds(5);
        }
        return ++generation;
    }

    void failed(unsigned request) {
        if (generation == request) app = 0;
    }

    int delayMs(const SERVER_DATA& server, Clock::time_point now = Clock::now()) {
        constexpr int delays[] = {500, 900, 1350};
        if (app && app == server.currentGame && server.paired && server.foundationCandidate &&
            pc == server.profileId && route == server.route() && attempts < 3 &&
            now + std::chrono::milliseconds(delays[attempts]) < deadline)
            return delays[attempts++];
        app = 0;
        return 0;
    }
};
}
