// SPDX-License-Identifier: GPL-3.0-or-later
// Link the Switch HTTP adapter against desktop curl and a temporary identity.
#include "Abr.hpp"
#include "CryptoManager.hpp"
#include "CurlHandle.hpp"
#include "NetworkProbe.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
#include <openssl/rand.h>
#include <thread>

using namespace foundation;
using namespace std::chrono_literals;

Data OpenSSLCryptoManager::random_bytes(size_t n) {
    Data data(n);
    assert(RAND_bytes(data.bytes(), n) == 1);
    return data;
}

CURL* makeCurl() {
    auto* c = curl_easy_init();
    assert(c);
    assert(curl_easy_setopt(c, CURLOPT_CAINFO, "ca.pem") == CURLE_OK);
    assert(curl_easy_setopt(c, CURLOPT_SSLCERT, "client.pem") == CURLE_OK);
    assert(curl_easy_setopt(c, CURLOPT_SSLKEY, "client.key") == CURLE_OK);
    assert(curl_easy_setopt(c, CURLOPT_NOPROXY, "*") == CURLE_OK);
    // The production factory starts in this mode. Only ABR needs the 400 body.
    assert(curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L) == CURLE_OK);
    return c;
}

void freeCurl(CURL* c) { curl_easy_cleanup(c); }

static void probe(const Endpoint& host) {
    assert(supportsNetworkProbe(host));
    std::atomic_bool cancel{false};
    const auto ok = runNetworkProbe(host, cancel);
    assert(ok.status == ProbeStatus::Complete && ok.mbps > 0);
    assert(ok.responseMs > 0 && ok.variationMs >= 0);
    for (auto status : {ProbeStatus::Limited, ProbeStatus::Streaming, ProbeStatus::Failed,
                        ProbeStatus::Failed, ProbeStatus::Failed, ProbeStatus::Failed, ProbeStatus::Failed})
        assert(runNetworkProbe(host, cancel).status == status);

    // Wait for the host's first bytes instead of guessing how long TLS setup takes.
    ProbeResult result;
    std::thread worker([&] { result = runNetworkProbe(host, cancel); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!std::ifstream("sending")) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(10ms);
    }
    const auto start = std::chrono::steady_clock::now();
    cancel = true;
    worker.join();
    assert(result.status == ProbeStatus::Failed);
    assert(std::chrono::steady_clock::now() - start < 3s);
    assert(runNetworkProbe(host, cancel).status == ProbeStatus::Failed);
}

static void bitrate(const Endpoint& host) {
    AbrCapabilities caps;
    assert(supportsBitrate(host, caps) && caps.feedback && caps.hostLimit == 13000);
    auto channel = makeAbrChannel(host);
    AbrState state(5000, 100000, caps);
    const Window clean{60, 0, 60, 60, 9, false};
    assert(state.select(*channel, AbrMode::Balanced, 5000) && state.remote);
    assert(state.update(*channel, clean, 2, 0) && state.target == 5250);
    // Reuse the same easy handle across POST, GET, and POST again.
    assert(state.select(*channel, state.mode, 6300) && state.remote && state.base == 6300);
    assert(state.update(*channel, clean, 2, 0) && state.target == 6615);
    assert(state.select(*channel, AbrMode::Off, 6300) && !state.remote && state.target == 6300);
    assert(state.select(*channel, AbrMode::Balanced, 6300) && state.remote);

    // Independent calls from a saved state. No production retry on an ambiguous response.
    auto snapshot = state;
    assert(!snapshot.update(*channel, clean, 2, 0)); // 400, no session
    assert(snapshot.remote && snapshot.target == 6300);
    assert(!snapshot.update(*channel, clean, 2, 0)); // 503, disabled message
    assert(snapshot.remote && snapshot.target == 6300);
    assert(state.update(*channel, clean, 2, 0));     // 400, explicitly disabled
    assert(!state.remote && !state.supported && state.mode == AbrMode::Balanced && state.target == 6300);
    assert(state.update(*channel, clean, 2, 6600) && state.target == 6600);
    // A nominally successful XML body with an HTTP error must still fail.
    assert(!state.select(*channel, AbrMode::Off, 6300));
    assert(state.mode == AbrMode::Off && state.base == 6600 && state.target == 6600);
    channel->cancelled = true;
    assert(!channel->setTarget(6300));
}

int main(int argc, char** argv) {
    assert(argc == 2);
    assert(curl_global_init(CURL_GLOBAL_ALL) == CURLE_OK);
    const Endpoint host{argv[1], "server.pub", "test-client"};
    const Endpoint wrongPin{argv[1], "client.pub", "test-client"};
    AbrCapabilities caps;
    assert(!supportsNetworkProbe(wrongPin));
    assert(!supportsBitrate(wrongPin, caps));
    assert(!supportsNetworkProbe({"http://localhost:1", host.pin, {}}));
    probe(host);
    bitrate(host);
    curl_global_cleanup();
}
