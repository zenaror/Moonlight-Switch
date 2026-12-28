// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "../foundation/Displays.hpp"
#include "../foundation/Commands.hpp"
#include "../foundation/NetworkProbe.hpp"
#include "../foundation/Abr.hpp"
#include "CryptoManager.hpp"
#include <chrono>
#include <curl/curl.h>
#include <memory>
#include <utility>
#include "CurlHandle.hpp"

namespace foundation {
namespace {
size_t receive(char* bytes, size_t size, size_t count, void* context) {
    auto& body = *static_cast<std::string*>(context);
    if (!size || count > (32768 - body.size()) / size) return 0;
    body.append(bytes, size * count);
    return size * count;
}

using Handle = std::unique_ptr<CURL, decltype(&freeCurl)>;
Handle pairedHandle(const Endpoint& endpoint) {
    Handle handle(makeCurl(), freeCurl);
    CURL* curl = handle.get();
    if (!curl || endpoint.baseUrl.compare(0, 8, "https://") != 0 ||
        curl_easy_setopt(curl, CURLOPT_VERBOSE, 0L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L) != CURLE_OK ||
        // Existing GameStream pairings can predate server certificate storage.
        // When a pin is available it is mandatory, even if the backend rejects it.
        (!endpoint.pin.empty() && curl_easy_setopt(curl, CURLOPT_PINNEDPUBLICKEY,
                                                  endpoint.pin.c_str()) != CURLE_OK))
        handle.reset();
    return handle;
}

HttpReply performRequest(CURL* curl, const std::string& url, const std::string* json) {
    HttpReply reply;
    if (!curl || curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) != CURLE_OK ||
        (json ? curl_easy_setopt(curl, CURLOPT_COPYPOSTFIELDS, json->c_str())
              : curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L)) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 1500L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &reply.body) != CURLE_OK ||
        curl_easy_perform(curl) != CURLE_OK) return {};
    if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &reply.status) != CURLE_OK) return {};
    return reply;
}

std::string request(CURL* curl, const std::string& url, const std::string* json = nullptr) {
    auto reply = performRequest(curl, url, json);
    return reply.status == 200 ? std::move(reply.body) : std::string{};
}

std::string get(const Endpoint& endpoint, const std::string& path) {
    if (path.empty()) return {};
    return request(pairedHandle(endpoint).get(), endpoint.baseUrl + path);
}

using Clock = std::chrono::steady_clock;
struct Transfer {
    ProbeSample sample;
    Clock::time_point start{};
};

size_t probeHeader(char* bytes, size_t size, size_t count, void* context) {
    auto& transfer = *static_cast<Transfer*>(context);
    std::string_view line(bytes, size * count);
    if (!transfer.sample.header(line)) return 0;
    if (line == "\r\n" || line == "\n") transfer.start = Clock::now();
    return line.size();
}

size_t probeBody(char*, size_t size, size_t count, void* context) {
    auto& transfer = *static_cast<Transfer*>(context);
    return transfer.sample.consume(size * count) ? size * count : 0;
}

int checkCancel(void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return static_cast<const std::atomic_bool*>(context)->load() ? 1 : 0;
}

// One reusable connection per session, even when reporting every second.
class AbrHttp final : public AbrChannel {
    Endpoint host;
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{
        curl_slist_append(nullptr, "Content-Type: application/json"), curl_slist_free_all};
    Handle handle;
public:
    explicit AbrHttp(const Endpoint& endpoint) : host(endpoint), handle(pairedHandle(endpoint)) {
        CURL* curl = handle.get();
        if (!curl || !headers ||
            // Feedback v1 distinguishes a disabled controller from a lost
            // session in the body of HTTP 400. Other calls still require 200.
            curl_easy_setopt(curl, CURLOPT_FAILONERROR, 0L) != CURLE_OK ||
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get()) != CURLE_OK ||
            curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &cancelled) != CURLE_OK ||
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, checkCancel) != CURLE_OK ||
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L) != CURLE_OK) handle.reset();
    }
    bool setTarget(int kbps) override {
        const auto path = bitratePath(host.client, kbps);
        return !cancelled && !path.empty() &&
            bitrateResponse(request(handle.get(), host.baseUrl + path), host.client, kbps);
    }
    std::string configure(const std::string& body) override {
        if (cancelled) return {};
        return request(handle.get(), host.baseUrl + "/api/abr", &body);
    }
    HttpReply feedback(const std::string& body) override {
        if (cancelled) return {};
        return performRequest(handle.get(), host.baseUrl + "/api/abr/feedback", &body);
    }
};
}

std::shared_ptr<AbrChannel> makeAbrChannel(const Endpoint& host) {
    return std::make_shared<AbrHttp>(host);
}

bool supportsNetworkProbe(const Endpoint& host) {
    return networkProbeBytes(get(host, probeCapabilitiesPath)) != 0;
}

ProbeResult runNetworkProbe(const Endpoint& host, const std::atomic_bool& cancelled) {
    auto handle = pairedHandle(host);
    auto* curl = handle.get();
    if (!curl || curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &cancelled) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, checkCancel) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L) != CURLE_OK) return {};

    std::array<double, 4> requests{};
    size_t bytes = 0;
    for (double& ms : requests) {
        if (cancelled.load()) return {};
        auto start = Clock::now();
        auto response = request(curl, host.baseUrl + probeCapabilitiesPath);
        ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        auto advertised = networkProbeBytes(response);
        if (!advertised || (bytes && bytes != advertised)) return {};
        bytes = advertised;
    }
    const auto token = CryptoManager::random_bytes(16);
    if (token.size() != 16 || cancelled.load()) return {};
    const auto hex = token.hex();
    const std::string nonce(reinterpret_cast<const char*>(hex.bytes()), hex.size());
    const auto url = host.baseUrl + probePath + "?bytes=" + std::to_string(bytes) + "&nonce=" + nonce;
    Transfer transfer{ProbeSample(bytes, nonce)};
    if (curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 10000L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, probeHeader) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &transfer) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, probeBody) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer) != CURLE_OK) return {};

    auto result = curl_easy_perform(curl);
    auto end = Clock::now();
    long status = 0;
    if (cancelled.load() || curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK)
        return {};
    if (status == 409) return {ProbeStatus::Streaming};
    if (status == 429) return {ProbeStatus::Limited};
    if (status != 200 || result != CURLE_OK || transfer.start == Clock::time_point{}) return {};
    return transfer.sample.measure(std::chrono::duration<double>(end - transfer.start).count(), requests);
}

std::vector<Display> listDisplays(const Endpoint& host) {
    return parseDisplays(get(host, "/displays"));
}
bool submitCommand(const Endpoint& host, const std::vector<Command>& list, size_t index) {
    return commandAcknowledged(get(host, commandPath(list, index)));
}

bool supportsBitrate(const Endpoint& host, AbrCapabilities& capabilities) {
    auto handle = pairedHandle(host);
    capabilities = {};
    if (!bitrateResponse(request(handle.get(), host.baseUrl + "/bitrate"))) return false;
    capabilities = parseAbrCapabilities(request(handle.get(), host.baseUrl + "/api/abr/capabilities"));
    return !capabilities.hostLimit || capabilities.hostLimit >= 500;
}
}
#endif
