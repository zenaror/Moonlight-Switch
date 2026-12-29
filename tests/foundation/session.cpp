// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/libgamestream/client.h"
#include "../../app/src/streaming/switch/QuitRefresh.hpp"
#include "../../app/src/streaming/switch/CatalogRetry.hpp"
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

    using namespace std::chrono_literals;
    const auto now = std::chrono::steady_clock::now();
    game::QuitRefresh refresh;
    host.profileId = "paired-pc";
    host.currentGame = 12;
    assert(!refresh.delayMs(host, now)); // plain disconnect
    refresh.begin(host, now);
    assert(refresh.delayMs(host, now) == 500);
    assert(refresh.delayMs(host, now + 500ms) == 900);
    assert(refresh.delayMs(host, now + 1400ms) == 1350);
    assert(!refresh.delayMs(host, now + 2750ms));
    refresh.begin(host, now);
    assert(!refresh.delayMs(host, now + 5s));
    auto stop = [&](SERVER_DATA other) {
        refresh.begin(host, now);
        assert(!refresh.delayMs(other, now));
        assert(!refresh.delayMs(host, now));
        refresh.begin(other, now);
        assert(!refresh.delayMs(host, now));
    };
    changed = host;
    changed.currentGame = 0;
    stop(changed);
    changed.currentGame = 13;
    stop(changed);
    changed = host;
    changed.profileId = "another-pc";
    stop(changed);
    changed = host;
    changed.httpsPort++;
    stop(changed);
    changed = host;
    changed.paired = false;
    stop(changed);
    changed = host;
    changed.foundationCandidate = false;
    stop(changed);
    refresh.begin(changed, now);
    assert(!refresh.delayMs(changed, now));
    const auto old = refresh.begin(host, now);
    const auto current = refresh.begin(host, now);
    refresh.failed(old);
    assert(refresh.delayMs(host, now) == 500);
    refresh.failed(current);
    assert(!refresh.delayMs(host, now));

    game::CatalogRetry catalog;
    assert(!catalog.take(GS_TIMEOUT, &host));
    for (int i = 0; i < 3; ++i) {
        catalog.loaded(&host);
        assert(catalog.take(GS_TIMEOUT, &host));
        assert(!catalog.take(GS_TIMEOUT, &host));
    }
    for (int status : {GS_FAILED, GS_CERT_MISMATCH, GS_IO_ERROR, GS_INVALID,
                       GS_CANCELLED, GS_ERROR, GS_OK}) {
        catalog.loaded(&host);
        assert(!catalog.take(status, &host));
        assert(!catalog.take(GS_TIMEOUT, &host));
    }
    auto refuse = [&](const SERVER_DATA* other) {
        catalog.loaded(&host);
        assert(!catalog.take(GS_TIMEOUT, other));
        assert(!catalog.take(GS_TIMEOUT, &host));
        catalog.loaded(other);
        assert(!catalog.take(GS_TIMEOUT, &host));
    };
    refuse(nullptr);
    for (int i = 0; i < 7; ++i) {
        changed = host;
        switch (i) {
        case 0: changed.paired = false; break;
        case 1: changed.foundationCandidate = false; break;
        case 2: changed.address.clear(); break;
        case 3: changed.httpsPort = 0; break;
        case 4: changed.profileId.clear(); break;
        case 5: changed.profileId = "different-pc"; break;
        case 6: ++changed.httpsPort; break;
        }
        refuse(&changed);
    }
    catalog.loaded(&host);
    changed = host;
    changed.currentGame = 0;
    assert(catalog.take(GS_TIMEOUT, &changed));
}
