// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/libgamestream/xml.h"
#include "../../app/src/libgamestream/errors.h"
#include "../../app/src/foundation/Commands.hpp"
#include <cassert>
#include <cstdlib>
#include <cstring>

// Only the byte container and the error sink depend on the rest of the app.
// Exercise the production Expat and Jansson paths without loading Borealis.
Data::Data(unsigned char* bytes, size_t size) : m_bytes(bytes), m_size(size) {}
Data::~Data() = default;
void gs_set_error(std::string) {}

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
}
