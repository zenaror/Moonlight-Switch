// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <expat.h>
#include <climits>
#include <string_view>

namespace foundation {
enum class SessionAction { Launch, Resume, Cancel };

// A session reply can include unrelated metadata such as appInstance and
// sessionUrl0. Only a single direct result element can confirm the action.
inline bool sessionAccepted(std::string_view xml, SessionAction action) {
    if (xml.empty() || xml.size() > INT_MAX) return false;
    struct Reply {
        SessionAction action;
        int depth = 0;
        bool ok = false, seen = false, reading = false, one = false;
    } reply{action};

    const auto parser = XML_ParserCreate("UTF-8");
    if (!parser) return false;
    XML_SetUserData(parser, &reply);
    XML_SetElementHandler(parser, [](void* context, const char* tag, const char** attrs) {
        auto& r = *static_cast<Reply*>(context);
        const std::string_view name(tag);
        if (++r.depth == 1) {
            if (name != "root") return;
            for (; *attrs; attrs += 2)
                if (std::string_view(*attrs) == "status_code") r.ok = std::string_view(attrs[1]) == "200";
        } else if (r.depth == 2 && (name == "gamesession" || name == "resume" || name == "cancel")) {
            // Older hosts can use gamesession for resume, but never accept
            // it alongside a second, potentially conflicting result.
            const bool matches = (name == "cancel" && r.action == SessionAction::Cancel) ||
                                 (name == "resume" && r.action == SessionAction::Resume) ||
                                 (name == "gamesession" && r.action != SessionAction::Cancel);
            if (!matches || r.seen) r.ok = false;
            r.reading = r.seen = true;
        } else if (r.reading) r.ok = false;
    }, [](void* context, const char*) {
        auto& r = *static_cast<Reply*>(context);
        if (r.depth-- == 2) r.reading = false;
    });
    XML_SetCharacterDataHandler(parser, [](void* context, const char* text, int length) {
        auto& r = *static_cast<Reply*>(context);
        if (!r.reading) return;
        for (const char c : std::string_view(text, length)) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
            if (c == '1' && !r.one) r.one = true;
            else r.ok = false;
        }
    });
    const auto status = XML_Parse(parser, xml.data(), static_cast<int>(xml.size()), XML_TRUE);
    XML_ParserFree(parser);
    return status == XML_STATUS_OK && reply.ok && reply.one;
}
}
