// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/libgamestream/xml.h"
#include "../../app/src/libgamestream/errors.h"
#include "../../app/src/libgamestream/AppCommands.hpp"
#include <cassert>
#include <cstdlib>
#include <cstring>

// Only the byte container and the error sink depend on the rest of the app.
// Exercise the production Expat and Jansson paths without loading Borealis.
Data::Data(unsigned char* bytes, size_t size) : m_bytes(bytes), m_size(size) {}
Data::~Data() = default;
void gs_set_error(std::string) {}

static std::string reply;
static unsigned requests;
int gs_applist(PSERVER_DATA server, PAPP_LIST* list) {
    ++requests;
    assert(server->serverInfo.address == server->address.c_str());
    assert(server->address == "host.test" && server->pinnedKey == "pin");
    Data data(reply.data(), reply.size());
    if (xml_status(data) != GS_OK) return GS_ERROR;
    return xml_applist(data, list);
}

int main() {
    std::string xml = R"(<root status_code="200">
        <App><AppTitle>Game</AppTitle><ID>5</ID><SuperCmds>null</SuperCmds></App>
        <App><AppTitle>_Desktop</AppTitle><ID>7</ID><SuperCmds>[
            {"id":"AbC0_9-xQ2", "name":"A &amp; B"}
        ]</SuperCmds></App>
        <App><AppTitle>Old</AppTitle><ID>9</ID></App>
    </root>)";
    Data data(xml.data(), xml.size());
    PAPP_LIST list = nullptr;
    assert(xml_status(data) == GS_OK && xml_applist(data, &list) == GS_OK);
    assert(list && list->id == 9 && !list->commands);
    auto* desktop = list->next;
    assert(desktop && desktop->id == 7 && !strcmp(desktop->name, "_Desktop"));
    auto commands = foundation::parseCommands(desktop->commands);
    assert(commands.size() == 1 && commands[0].label == "A & B");
    assert(foundation::commandPath(commands, 0) == "/supercmd?cmdId=AbC0_9-xQ2");
    assert(desktop->next && foundation::parseCommands(desktop->next->commands).empty());
    while (list) {
        PAPP_LIST app = list;
        list = app->next;
        free(app->commands);
        free(app->name);
        free(app);
    }
    std::string cut = "<root><App><AppTitle>Game</AppTitle><SuperCmds>[";
    Data truncated(cut.data(), cut.size());
    assert(xml_applist(truncated, &list) == GS_INVALID && !list);
    std::string denied = R"(<root status_code="403" status_message="denied"/>)";
    Data error(denied.data(), denied.size());
    assert(xml_status(error) == GS_ERROR);

    using namespace foundation;
    SERVER_DATA pc{};
    pc.address = "host.test";
    pc.httpsPort = 47984;
    pc.pinnedKey = "pin";
    pc.currentGame = 7;
    reply = xml;
    assert(!readAppMenu(pc, 7));
    pc.paired = true;
    assert(!readAppMenu(pc, 7));
    pc.foundationCandidate = true;
    assert(!readAppMenu(pc, 0) && !readAppMenu(pc, 5) && !requests);
    auto menu = readAppMenu(pc, 7);
    assert(menu && menu->size() == 1 && requests == 1);
    assert((*menu)[0].id == "AbC0_9-xQ2");
    assert(sameMenu(pc, pc, 7));
    auto other = pc;
    other.address += ".local";
    assert(!sameMenu(pc, other, 7));
    other = pc;
    other.pinnedKey.clear();
    assert(!sameMenu(pc, other, 7));
    other = pc;
    other.currentGame = 8;
    assert(!sameMenu(pc, other, 7));
    other = pc;
    other.profileId = "different";
    assert(!sameMenu(pc, other, 7));
    reply = denied;
    assert(!readAppMenu(pc, 7));
    reply = cut;
    assert(!readAppMenu(pc, 7));

    const std::string id = "<ID>7</ID>";
    const std::string cmd = R"(<SuperCmds>[{"id":"ok","name":"Test"}]</SuperCmds>)";
    const std::string app = "<App>" + id + cmd + "</App>";
    for (const std::string& rows : {
            app + app, "<App>" + id + id + cmd + "</App>",
            "<App>" + id + cmd + cmd + "</App>",
            "<App><ID>7x</ID>" + cmd + "</App>",
            "<App>" + id + "</App>" + cmd,
            "<App>" + id + "<Other>" + cmd + "</Other></App>",
            "<App>" + id + app + "</App>"}) {
        reply = "<root status_code='200'>" + rows + "</root>";
        const auto result = readAppMenu(pc, 7);
        assert(result && result->empty());
    }
}
