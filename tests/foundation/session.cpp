// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/libgamestream/client.h"
#include <cassert>

int main() {
    SERVER_DATA host{};
    host.address = "example.test";
    host.httpsPort = 47984;
    host.hostname = "Game PC";
    host.mac = "test";
    host.paired = host.foundationCandidate = host.displaySupport = true;
    auto selected = host;
    selected.displayQuery = "&useVdd=1";
    selected.bitrateClient = "old-session";
    auto refreshed = host;
    refreshed.inheritDisplay(selected);
    assert(refreshed.displayQuery == selected.displayQuery);
    assert(refreshed.bitrateClient.empty());

    auto reject = [&](SERVER_DATA other) {
        other.inheritDisplay(selected);
        assert(other.displayQuery.empty());
    };
    auto changed = host;
    changed.paired = false;
    reject(changed);
    changed = host;
    changed.displaySupport = false;
    reject(changed);
    changed = host;
    changed.foundationCandidate = false;
    reject(changed);
    changed = host;
    changed.httpsPort++;
    reject(changed);
    for (auto field : {&SERVER_DATA::address, &SERVER_DATA::mac,
                       &SERVER_DATA::hostname, &SERVER_DATA::pinnedKey}) {
        changed = host;
        changed.*field = "other";
        reject(changed);
    }
    selected.pinnedKey = host.pinnedKey = "test-key";
    selected.displayQuery = "&useVdd=0&display_name=screen";
    host.inheritDisplay(selected);
    assert(host.displayQuery == selected.displayQuery);
}
