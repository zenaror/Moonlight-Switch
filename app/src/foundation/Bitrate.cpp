// SPDX-License-Identifier: GPL-3.0-or-later
#include "Bitrate.hpp"
#include <expat.h>
#include <cstring>

namespace foundation {
std::string bitratePath(const std::string& client, int kbps) {
    if (kbps < 1 || kbps > 800000 || client.empty() || client.size() > 64 ||
        client.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
        return {};
    return "/bitrate?bitrate=" + std::to_string(kbps) + "&clientname=" + client;
}

namespace {
struct Reply {
    int depth = 0;
    bool valid = true, seen = false;
    std::string code, message, name, rate, value;
};
void XMLCALL start(void* context, const char* tag, const char** attrs) {
    auto& r = *static_cast<Reply*>(context);
    if (++r.depth == 1) {
        r.valid = std::strcmp(tag, "root") == 0;
        for (; *attrs; attrs += 2) {
            if (!std::strcmp(*attrs, "status_code")) r.code = attrs[1];
            if (!std::strcmp(*attrs, "status_message")) r.message = attrs[1];
            if (!std::strcmp(*attrs, "clientname")) r.name = attrs[1];
            if (!std::strcmp(*attrs, "bitrate")) r.rate = attrs[1];
        }
    } else if (r.depth == 2 && !r.seen && !std::strcmp(tag, "bitrate")) {
        r.seen = true;
    } else r.valid = false;
}
void XMLCALL end(void* context, const char*) {
    --static_cast<Reply*>(context)->depth;
}
void XMLCALL characters(void* context, const char* text, int length) {
    auto& r = *static_cast<Reply*>(context);
    if (r.depth == 2) r.value.append(text, length);
}
}

bool bitrateResponse(const std::string& xml, const std::string& client, int kbps) {
    if (xml.empty() || xml.size() > 4096 || xml.find("<!DOCTYPE") != std::string::npos ||
        xml.find('\0') != std::string::npos) return false;
    Reply reply;
    auto parser = XML_ParserCreate("UTF-8");
    if (!parser) return false;
    XML_SetUserData(parser, &reply);
    XML_SetElementHandler(parser, start, end);
    XML_SetCharacterDataHandler(parser, characters);
    const bool ok = XML_Parse(parser, xml.data(), static_cast<int>(xml.size()), 1) == XML_STATUS_OK;
    XML_ParserFree(parser);
    if (!ok || !reply.valid || !reply.seen) return false;
    if (client.empty() && kbps == 0)
        return reply.code == "400" && reply.message == "Missing bitrate parameter" && reply.value == "0";
    return !bitratePath(client, kbps).empty() && reply.code == "200" && reply.value == "1" &&
           reply.name == client && reply.rate == std::to_string(kbps);
}
}
