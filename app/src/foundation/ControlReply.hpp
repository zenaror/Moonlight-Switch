// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstring>
#include <expat.h>
#include <string>

// Foundation returns a root status and exactly one result element.
namespace foundation::detail {
struct ControlReply {
    const char* child = nullptr;
    int depth = 0;
    bool valid = true, seen = false;
    std::string code, message, name, rate, value;
};
inline void XMLCALL start(void* context, const char* tag, const char** attrs) {
    auto& r = *static_cast<ControlReply*>(context);
    if (++r.depth == 1) {
        r.valid = std::strcmp(tag, "root") == 0;
        for (; *attrs; attrs += 2) {
            if (!std::strcmp(*attrs, "status_code")) r.code = attrs[1];
            if (!std::strcmp(*attrs, "status_message")) r.message = attrs[1];
            if (!std::strcmp(*attrs, "clientname")) r.name = attrs[1];
            if (!std::strcmp(*attrs, "bitrate")) r.rate = attrs[1];
        }
    } else if (r.depth == 2 && !r.seen && !std::strcmp(tag, r.child)) {
        r.seen = true;
    } else r.valid = false;
}
inline void XMLCALL end(void* context, const char*) {
    --static_cast<ControlReply*>(context)->depth;
}
inline void XMLCALL characters(void* context, const char* text, int length) {
    auto& r = *static_cast<ControlReply*>(context);
    if (r.depth == 2) r.value.append(text, length);
}

inline bool parseControlReply(const std::string& xml, const char* child, ControlReply& reply) {
    if (xml.empty() || xml.size() > 4096 || xml.find("<!DOCTYPE") != std::string::npos ||
        xml.find('\0') != std::string::npos) return false;
    reply = {};
    reply.child = child;
    auto parser = XML_ParserCreate("UTF-8");
    if (!parser) return false;
    XML_SetUserData(parser, &reply);
    XML_SetElementHandler(parser, start, end);
    XML_SetCharacterDataHandler(parser, characters);
    const bool ok = XML_Parse(parser, xml.data(), static_cast<int>(xml.size()), 1) == XML_STATUS_OK;
    XML_ParserFree(parser);
    return ok && reply.valid && reply.seen;
}
}
