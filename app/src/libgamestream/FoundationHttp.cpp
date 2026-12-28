// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "../foundation/Displays.hpp"
#include "../foundation/Commands.hpp"
#include <curl/curl.h>
#include <memory>
#include "CurlHandle.hpp"

namespace foundation {
namespace {
size_t receive(char* bytes, size_t size, size_t count, void* context) {
    auto& body = *static_cast<std::string*>(context);
    if (!size || count > (32768 - body.size()) / size) return 0;
    body.append(bytes, size * count);
    return size * count;
}

std::string get(const Endpoint& endpoint, const std::string& path) {
    if (path.empty() || endpoint.baseUrl.compare(0, 8, "https://") != 0)
        return {};
    std::string body;
    const auto url = endpoint.baseUrl + path;
    std::unique_ptr<CURL, decltype(&freeCurl)> handle(makeCurl(), freeCurl);
    CURL* curl = handle.get();
    if (!curl || curl_easy_setopt(curl, CURLOPT_VERBOSE, 0L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) != CURLE_OK ||
        // Existing GameStream pairings can predate server certificate storage.
        // When a pin is available it is mandatory, even if the backend rejects it.
        (!endpoint.pin.empty() && curl_easy_setopt(curl, CURLOPT_PINNEDPUBLICKEY,
                                                  endpoint.pin.c_str()) != CURLE_OK) ||
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 1500L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body) != CURLE_OK ||
        curl_easy_perform(curl) != CURLE_OK) return {};
    long status = 0;
    if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK || status != 200)
        return {};
    return body;
}
}
std::vector<Display> listDisplays(const Endpoint& host) {
    return parseDisplays(get(host, "/displays"));
}
bool submitCommand(const Endpoint& host, const std::vector<Command>& list, size_t index) {
    const auto response = get(host, commandPath(list, index));
    return response.find("status_code=\"200\"") != std::string::npos &&
           response.find("<supercmd>1</supercmd>") != std::string::npos;
}

bool supportsBitrate(const Endpoint& host) {
    return bitrateResponse(get(host, "/bitrate"));
}
bool requestBitrate(const Endpoint& host, int kbps) {
    return bitrateResponse(get(host, bitratePath(host.client, kbps)), host.client, kbps);
}
}
#endif
