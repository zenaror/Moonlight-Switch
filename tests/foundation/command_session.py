"""Replay command selection, revalidation, interruption and confirmation offline."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method

fixture = r"""
#include "AppCommands.hpp"
#include <cassert>
#include <cstring>
#include <deque>
#include <functional>

using namespace foundation;
static std::deque<std::function<void()>> queue;
static unsigned requests, executions;
static std::string reply, message;
static bool ack = true;

int gs_applist(PSERVER_DATA, PAPP_LIST* list) {
    ++requests;
    if (reply.empty()) return GS_ERROR;
    *list = static_cast<PAPP_LIST>(calloc(1, sizeof(APP_LIST)));
    (*list)->id = 1;
    (*list)->commands = strdup(reply.c_str());
    return GS_OK;
}
bool foundation::submitCommand(const Endpoint& ep, const CommandList& commands, size_t index) {
    assert(ep.baseUrl == "https://host.test:47984" && ep.pin == "pin");
    assert(commandPath(commands, index) == "/supercmd?cmdId=abc");
    ++executions;
    return ack;
}

namespace brls {
void async(std::function<void()> job) { queue.push_back(job); }
void sync(std::function<void()> job) { queue.push_back(job); }
}
static void step() {
    assert(!queue.empty());
    auto next = queue.front();
    queue.pop_front();
    next();
}
static void drain() { while (!queue.empty()) step(); }
struct Application { static void notify(const char* msg) { message = msg; } };
const char* operator""_i18n(const char* text, size_t) { return text; }

struct GameStreamClient {
    SERVER_DATA pc{};
    static GameStreamClient& instance() { static GameStreamClient client; return client; }
    SERVER_DATA server_data(int) { return pc; }
    const SERVER_DATA* cachedServer(int) { return &pc; }
};
struct Session {
    uint64_t seq = 1;
    bool active = true;
    bool is_active() const { return active; }
    uint64_t generation() const { return seq; }
};
static Session dataSession;
static Session* session = &dataSession;
struct StreamingView {
    bool *deletionToken = nullptr;
    int *deletionTokenCounter = nullptr;
    bool terminated = false, windowFocused = true;
    int host = 0;
    std::shared_ptr<std::atomic_bool> commandTask;
    struct { int app_id = 1; bool menuKnown = false; CommandList commands; } app;
    void checkCommands(std::optional<Command> cmd = {});
    void sendCommand(const Endpoint&, size_t);
    void cancelCommands();
    ~StreamingView() {
        cancelCommands();
        if (deletionToken) *deletionToken = true;
    }
};
"""
scenarios = r"""
int main() {
    auto& server = GameStreamClient::instance().pc;
    server.address = "host.test";
    server.httpsPort = 47984;
    server.currentGame = 1;
    server.pinnedKey = "pin";
    StreamingView stream;
    stream.checkCommands();
    assert(queue.empty());
    server.foundationCandidate = server.paired = true;
    reply = R"([{"id":"abc","name":"First"}])";
    stream.checkCommands(); // Favorite, metadata only.
    drain();
    assert(requests == 1 && !executions && stream.app.menuKnown);
    const Command selected = stream.app.commands.at(0);

    reply = R"([{"id":"abc","name":"Other"}])";
    stream.checkCommands(selected);
    drain();
    assert(!executions && message == "settings/cmd_unavailable");
    assert(stream.app.commands.at(0).label == "Other");
    reply.clear();
    stream.checkCommands(selected);
    drain();
    assert(!executions);

    reply = R"([{"id":"other","name":"First"},{"id":"abc","name":"First"}])";
    stream.checkCommands(selected);
    stream.checkCommands(selected); // Duplicate during preflight.
    step();
    step();
    stream.checkCommands(selected); // Duplicate during submission.
    drain();
    assert(executions == 1 && requests == 4 && message == "settings/cmd_sent");

    stream.checkCommands(selected);
    step();
    server.currentGame = 2;
    drain();
    server.currentGame = 1;
    assert(executions == 1);
    stream.checkCommands(selected);
    step();
    step();
    stream.cancelCommands(); // A queued send must not survive a reconnect.
    ++session->seq;
    drain();
    assert(executions == 1);
    {
        StreamingView transient;
        transient.checkCommands(selected);
        step();
    }
    drain();
    assert(executions == 1);
    ack = false;
    stream.checkCommands(selected);
    drain();
    assert(executions == 2 && message == "settings/cmd_unknown");
}
"""
src = ROOT / "app/src"
views = (ROOT / "extern/borealis/library/include/borealis/core/view.hpp").read_text()
macros = views[views.index("#define ASYNC_RETAIN"):views.index("// Avoid conflicts with macro definitions")]
view = (src / "streaming_view.cpp").read_text()
actions = "\n".join(method(view, "void StreamingView::" + name + "(")
                    for name in ("cancelCommands", "checkCommands", "sendCommand"))
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "command-session"
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", *sys.argv[1:], "-DPLATFORM_SWITCH",
                    "-I" + str(src / "libgamestream"), "-I" + str(src / "crypto"),
                    "-I" + str(ROOT / "extern/moonlight-common-c/src"), "-x", "c++", "-",
                    src / "foundation/Commands.cpp", "-l:libjansson.so.4", "-lexpat", "-o", binary],
                   input=fixture + macros + actions + scenarios, text=True, check=True)
    subprocess.run([binary], check=True)
print("PASS command session")
