// SPDX-License-Identifier: GPL-3.0-or-later
#include "Bitrate.hpp"
#include "ControlReply.hpp"

namespace foundation {
std::string bitratePath(const std::string& client, int kbps) {
    if (kbps < 1 || kbps > 800000 || client.empty() || client.size() > 64 ||
        client.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
        return {};
    return "/bitrate?bitrate=" + std::to_string(kbps) + "&clientname=" + client;
}

bool bitrateResponse(const std::string& xml, const std::string& client, int kbps) {
    detail::ControlReply reply;
    if (!detail::parseControlReply(xml, "bitrate", reply)) return false;
    if (client.empty() && kbps == 0)
        return reply.code == "400" && reply.message == "Missing bitrate parameter" && reply.value == "0";
    return !bitratePath(client, kbps).empty() && reply.code == "200" && reply.value == "1" &&
           reply.name == client && reply.rate == std::to_string(kbps);
}
}
