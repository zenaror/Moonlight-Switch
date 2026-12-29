// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../libgamestream/client.h"
#include "../../libgamestream/errors.h"

namespace game {
// One retry per successfully displayed Foundation catalog. The same allowance
// covers both reads, even if /serverinfo succeeds on the second attempt.
class CatalogRetry {
    std::string pc, route;

    static bool eligible(const SERVER_DATA* server) {
        return server && server->paired && server->foundationCandidate &&
               !server->profileId.empty() && !server->address.empty() && server->httpsPort;
    }

public:
    void loaded(const SERVER_DATA* server) {
        pc.clear();
        route.clear();
        if (eligible(server)) {
            pc = server->profileId;
            route = server->route();
        }
    }

    bool take(int status, const SERVER_DATA* server) {
        const bool retry = status == GS_TIMEOUT && eligible(server) &&
                           pc == server->profileId && route == server->route();
        pc.clear();
        route.clear();
        return retry;
    }
};
} // namespace game
