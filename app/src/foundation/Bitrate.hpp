// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

namespace foundation {
struct Endpoint {
    std::string baseUrl;
    std::string pin;
    std::string client;
};

// An empty query only asks the host to identify its bitrate handler.
std::string bitratePath(const std::string& client, int kbps);
bool bitrateResponse(const std::string& xml, const std::string& client = {}, int kbps = 0);
struct AbrCapabilities {
    bool feedback = false;
    int hostLimit = 0;
};
bool supportsBitrate(const Endpoint& endpoint, AbrCapabilities& capabilities);
}
