"""Exercise Switch connection handoff, cancellation and touch cleanup without a host."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method, stripped_header

fixture = r"""
#include <atomic>
#include <cassert>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "errors.h"
#include "switch/StreamStart.hpp"
using namespace std::chrono_literals;
static const auto ui = std::this_thread::get_id();
static std::vector<std::function<void()>> workers, pending;
static std::atomic_bool running, interrupted;
static bool failed;
static int calls, callbacks, cancelled, stops, active;
static void LiInterruptConnection() { interrupted = true; }
static void LiStopConnection() { assert(!running); ++stops; }
static std::string operator""_i18n(const char* s, size_t) { return s; }

namespace brls {
struct Logger {
    template<class... T> static void error(T...) {}
    template<class... T> static void info(T...) {}
};
void async(std::function<void()> f) { workers.push_back(f); }
void sync(std::function<void()> f) { pending.push_back(f); }
}
static void drain(std::vector<std::function<void()>>& queue) {
    auto batch = std::move(queue);
    queue.clear();
    for (auto& f : batch) f();
}
namespace headset { void stop() {} }
struct Server { int serverInfo = 7; };
static int LiStartConnection(int* data, int* config, int*, int*, int*, void*, int, void*, int) {
    assert(std::this_thread::get_id() != ui && *data == 7 && *config == 11);
    ++calls;
    running = true;
    if (calls == 3) {
        const auto limit = std::chrono::steady_clock::now() + 2s;
        while (!interrupted && std::chrono::steady_clock::now() < limit)
            std::this_thread::yield();
        assert(interrupted);
    }
    running = false;
    return failed || interrupted ? -1 : 0;
}
"""
stubs = r"""
constexpr int ML_ERROR_NO_VIDEO_TRAFFIC = -100;
std::function<void(GSResult<int>)> response;
struct GameStreamClient {
    static GameStreamClient& instance() { static GameStreamClient c; return c; }
    void start(const std::string&, int, int, const std::function<void(GSResult<int>)>& f,
               std::function<bool()>) {
        response = f;
    }
    void quit(const std::string&, ServerCallback<bool>&) {}
    Server server_data(const std::string&) { return {}; }
    std::shared_ptr<Server> streamServer(const std::string&) {
        assert(std::this_thread::get_id() == ui);
        return std::make_shared<Server>();
    }
};
struct Renderer { void invalidateHardwareResources() { assert(!running); } };
struct MoonlightSession {
    std::string m_address;
    int m_app_id{}, m_config{}, m_connection_callbacks{}, m_video_callbacks{}, m_audio_callbacks{};
    std::atomic_bool m_stop_requested{false};
    bool m_suspended{}, m_is_active{}, m_is_terminated{};
    int m_termination_error = 0;
    void handle_connection_terminated(int code);
    void recover() { assert(false); }
    Renderer renderer, *m_video_renderer = &renderer;
    void connection_started() { assert(std::this_thread::get_id() == ui); ++active; }
    void start(ServerCallback<bool>);
    void stop(int);
    std::shared_ptr<StreamStart> m_start;
};
"""
scenarios = r"""
static void notify(GSResult<bool> result) {
    assert(std::this_thread::get_id() == ui);
    ++callbacks;
    if (result.code() == GS_CANCELLED) ++cancelled;
    else assert(result.isSuccess() != failed);
}
static void run() {
    std::thread([] { drain(workers); }).join();
    drain(pending);
}
int main() {
    {
        MoonlightSession s;
        s.start(notify);
        response(GSResult<int>::success(11));
        run();
        assert(callbacks == 1 && calls == 1 && active == 1);
        s.stop(false);
        s.stop(false);
        assert(stops == 1);
    }
    {
        auto s = std::make_unique<MoonlightSession>();
        s->start(notify);
        s->stop(false);
        s.reset();
        response(GSResult<int>::success(11));
        run();
        assert(cancelled == 1 && calls == 1);
    }
    {
        MoonlightSession s;
        s.start(notify);
        response(GSResult<int>::success(11));
        s.stop(false);
    }
    run();
    assert(cancelled == 2 && callbacks == 3 && calls == 1);
    {
        MoonlightSession s;
        s.start(notify);
        response(GSResult<int>::success(11));
        std::thread([] { drain(workers); }).join();
        s.stop(false);
    }
    drain(pending);
    assert(cancelled == 3 && callbacks == 4 && calls == 2 && active == 1);
    {
        MoonlightSession s;
        s.start(notify);
        response(GSResult<int>::success(11));
        std::thread worker([] { drain(workers); });
        while (!running) std::this_thread::yield();
        s.stop(false);
        worker.join();
    }
    drain(pending);
    assert(cancelled == 4 && callbacks == 5 && active == 1);
    interrupted = false;
    failed = true;
    {
        MoonlightSession s;
        s.start(notify);
        response(GSResult<int>::success(11));
        run();
        s.stop(false);
    }
    {
        MoonlightSession s;
        s.start(notify);
        response(GSResult<int>::failure("launch rejected"));
        run();
        s.stop(false);
    }
    assert(callbacks == 7 && cancelled == 4 && active == 1 && calls == 4);
    for (auto code : {GS_TIMEOUT, GS_CANCELLED, GS_FAILED}) {
        MoonlightSession s;
        int delivered = 0;
        s.start([&](GSResult<bool> result) {
            assert(!result.isSuccess() && result.code() == code);
            ++delivered;
        });
        response(GSResult<int>::failure("server response", code));
        run();
        assert(delivered == 1 && active == 1 && calls == 4);
        s.stop(false);
    }
    // A receiver can announce the end before LiStartConnection returns.
    // Both UI tasks must run, but the late result must not reactivate playback.
    for (int code : {0, ML_ERROR_NO_VIDEO_TRAFFIC}) {
        for (bool startFailed : {false, true}) {
            failed = startFailed;
            MoonlightSession s;
            int delivered = 0;
            s.start([&](GSResult<bool> result) {
                assert(!result.isSuccess() && result.code() == GS_CANCELLED);
                ++delivered;
            });
            response(GSResult<int>::success(11));
            brls::sync([&] { s.handle_connection_terminated(code); });
            run();
            assert(active == 1 && delivered == 1 && !s.m_start);
            assert(s.m_is_terminated && s.m_termination_error == code);
            s.stop(false);
        }
    }
}
"""

def check(code, path, name):
    binary = path / name
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:], "-pthread",
                    "-DPLATFORM_SWITCH", "-Iapp/src/libgamestream", "-Iapp/src/streaming",
                    "-Iapp/src/crypto", "-Iextern/moonlight-common-c/src",
                    "-x", "c++", "-", "-o", str(binary)], input=code, text=True, check=True)
    subprocess.run([str(binary)], check=True, timeout=8)
    print("PASS", name)

def reconnect_fixture(src):
    view = (src / "streaming_view.cpp").read_text()
    draw = method(view, "void StreamingView::draw(")
    before_video = draw[draw.index("if (!windowFocused)"):draw.index("session->draw(")]
    launch = view.index("session->start([ASYNC_TOKEN, generation")
    # Keep the first line aligned with the rest of the extracted callback.
    start = view.index("if (terminated) return;", launch)
    completion = view[view.rindex("\n", launch, start) + 1:
                      view.index("}, result.value().isSunshine());", launch)]
    return r"""
#include "errors.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

constexpr int ML_ERROR_NO_VIDEO_TRAFFIC = -100;
std::string operator""_i18n(const char* key, size_t) { return key; }
static int dialogs;
static std::string lastMessage;
static std::function<void()> closeDialog;
void showError(const std::string& message, std::function<void()> done) {
    ++dialogs;
    lastMessage = message;
    closeDialog = done;
}
struct Session {
    uint64_t gen = 1;
    int error = GS_OK, termination = 0;
    bool active = false, ended = false;
    uint64_t generation() const { return gen; }
    bool is_active() const { return active; }
    bool is_terminated() const { return ended; }
    int reconnectError() const { return error; }
    int termination_error() const { return termination; }
};
struct Loader {
    int calls = 0;
    bool hidden = false;
    void setHidden(bool value) { hidden = value; ++calls; }
};
struct Cancelled {
    int code() const { return GS_CANCELLED; }
    bool isSuccess() const { return false; }
    std::string error() const { return "unexpected"; }
};
struct Activity {
    bool hidden = false, overlay = true;
    struct Content {
        struct Fade {
            bool moving = false;
            bool isRunning() const { return moving; }
        } alpha;
    } content;
    Content* getContentView() { return &content; }
    bool isHidden() const { return hidden; }
    bool isTranslucent() const { return overlay; }
};
enum class TransitionAnimation { FADE };
struct Application {
    inline static std::vector<Activity*> stack;
    static auto getActivitiesStack() { return stack; }
    static void popActivity(TransitionAnimation) {
        assert(stack.size() > 1 && !stack.back()->hidden);
        stack.back()->hidden = true; // still on the stack until the fade completes
    }
};
struct StreamingView {
    Session state;
    Loader spinner;
    Session* session = &state;
    Loader* loader = &spinner;
    std::string statsText;
    uint64_t frameCounterSecond = 0;
    uint32_t frameCounterLostBase = 0, frameCounterLost = 0;
    uint64_t controlGeneration = 0;
    bool reconnectLoading = false, terminated = false, terminationReported = false;
    int exits = 0;
    bool windowFocused = true;
    Activity owner;
    Activity* getParentActivity() { return &owner; }
    void dismiss() {
        assert(Application::stack.back() == &owner);
        Application::popActivity(TransitionAnimation::FADE);
    }
    void terminate(bool quit) { assert(!quit); terminated = true; ++exits; }
    void updateReconnectIndicator();
    void reportTermination();
    void finishExit();
    void complete(uint64_t generation, Cancelled result) {
""" + completion + r"""
    }
    void draw() {
""" + before_video + r"""
        updateReconnectIndicator();
        controlGeneration = state.gen;
    }
};
""" + method(view, "void StreamingView::updateReconnectIndicator()") + method(
        view, "void StreamingView::finishExit()") + method(
        view, "void StreamingView::reportTermination()") + r"""
static void nestedExit(bool manual, int error) {
    StreamingView stream;
    Activity catalog, menu, picker, confirm, alert;
    auto& stack = Application::stack;
    stack = {&catalog, &stream.owner, &menu, &picker, &confirm};
    dialogs = 0;
    stream.state.error = error;
    if (manual) stream.terminate(false);
    else stream.state.ended = true;
    stream.windowFocused = false;
    stream.draw();
    assert(!confirm.hidden && !dialogs);
    stream.windowFocused = true;
    confirm.overlay = false; // unrelated full-screen activity
    stream.draw();
    assert(!confirm.hidden && !dialogs);
    confirm.overlay = true;
    for (auto* top : {&confirm, &picker, &menu}) {
        assert(stack.back() == top);
        top->content.alpha.moving = true;
        stream.draw();
        assert(!top->hidden);
        top->content.alpha.moving = false;
        stream.draw();
        stream.draw();
        assert(top->hidden && !dialogs && !stream.owner.hidden);
        stack.pop_back();
    }
    stream.draw();
    if (error != GS_OK) {
        assert(dialogs == 1 && !stream.terminated);
        stack.push_back(&alert);
        for (int i=0; i<30; ++i) stream.draw();
        assert(!alert.hidden && !stream.owner.hidden && dialogs == 1);
        stack.pop_back();
        closeDialog();
        closeDialog = {};
    }
    stream.draw();
    stream.draw();
    assert(stream.owner.hidden && stream.exits == 1);
    stack.pop_back();
    stream.draw();
    assert(stack.size() == 1 && !catalog.hidden);
    stack.clear();
}
int main() {
    nestedExit(false, GS_OK);
    nestedExit(false, GS_TIMEOUT);
    nestedExit(false, GS_FAILED);
    nestedExit(true, GS_OK);
    StreamingView v;
    v.draw();
    assert(v.spinner.calls == 0); // initial launch owns the spinner
    v.state.active = true;
    v.spinner.setHidden(true);
    v.statsText = "previous FEC";
    v.frameCounterSecond = 1;
    v.frameCounterLostBase = 27;
    v.frameCounterLost = 3;
    v.draw();
    assert(v.spinner.calls == 1 && !v.statsText.empty());
    assert(v.frameCounterSecond == 1 && v.frameCounterLostBase == 27 && v.frameCounterLost == 3);
    v.state.active = false;
    ++v.state.gen;
    for (int i=0;i<120;++i) v.draw();
    assert(v.spinner.calls == 2 && !v.spinner.hidden && v.statsText.empty());
    assert(!v.frameCounterSecond && !v.frameCounterLostBase && !v.frameCounterLost);
    ++v.state.gen;
    v.draw();
    assert(v.spinner.calls == 2);
    v.state.active = true;
    for (int i=0;i<120;++i) v.draw();
    assert(v.spinner.calls == 3 && v.spinner.hidden);
    v.statsText = "from before sleep";
    ++v.state.gen;
    v.draw();
    assert(v.statsText.empty() && v.spinner.calls == 3);
    for (int error : {GS_TIMEOUT, GS_FAILED, GS_OK}) {
        StreamingView failed;
        dialogs = 0;
        failed.state.error = error;
        failed.reportTermination();
        failed.reportTermination();
        if (error == GS_OK) {
            assert(dialogs == 0 && failed.exits == 1);
            continue;
        }
        assert(dialogs == 1 && failed.spinner.hidden && failed.exits == 0);
        assert(lastMessage == (error == GS_TIMEOUT ? "error/reconnect_timeout" : "error/reconnect_failed"));
        closeDialog();
        assert(failed.exits == 1);
    }
    StreamingView replaced;
    replaced.complete(replaced.state.gen + 1, {});
    assert(!replaced.spinner.calls && !replaced.exits);
    replaced.complete(replaced.state.gen, {});
    assert(replaced.spinner.hidden && replaced.exits == 1);
    StreamingView video;
    dialogs = 0;
    video.state.ended = true;
    video.state.termination = ML_ERROR_NO_VIDEO_TRAFFIC;
    video.complete(video.state.gen, {});
    assert(video.spinner.hidden && !video.exits && !dialogs);
    video.reportTermination();
    assert(lastMessage == "error/no_video" && dialogs == 1);
    closeDialog();
    assert(video.exits == 1);
}
"""

def touch_fixture(src):
    view = (ROOT / "extern/borealis/library/include/borealis/core/view.hpp").read_text()
    macros = view[view.index("#define ASYNC_RETAIN"):view.index("// Avoid conflicts with macro")]
    handler = method((src / "streaming_view.cpp").read_text(), "void StreamingView::handleInput(")
    tail = handler.split("MoonlightInputManager::instance().handleInput(keyboard != nullptr);", 1)[1]
    return macros + r"""
#include <cassert>
#include <cstddef>
#include <vector>
struct Application { inline static std::vector<int> currentTouchState{1}; };
struct StreamingView {
    size_t bottombarDelayTask = -1;
    bool* deletionToken = nullptr;
    int* deletionTokenCounter = nullptr;
    int scheduled = 0;
    void setBottomBarStatus(const char*) {}
    void cancelDelay(size_t) {}
    template<class F> size_t delay(int, F) { return ++scheduled; }
    void handleInput() {
""" + tail + r"""
};
int main() {
    StreamingView v;
    for (int i=0; i<600; ++i) v.handleInput();
    assert(v.scheduled == 0 && !v.deletionToken && !v.deletionTokenCounter);
}
"""

def launch_fixture(src):
    code = (src / "streaming/GameStreamClient.cpp").read_text()
    header = stripped_header(src / "streaming/GameStreamClient.hpp")
    legacy = (src / "libgamestream/client.cpp").read_text()
    data = (src / "crypto/Data.cpp").read_text()
    base = r"""
#include "client.h"
#include "errors.h"
#include "../foundation/Commands.hpp"
#include "switch/QuitRefresh.hpp"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <functional>
#include <map>
#include <thread>
#include <vector>
template<class T> struct Singleton {};
namespace brls { void async(std::function<void()>); }
struct Host {};
constexpr int CURLE_OK = 0;
std::string operator""_i18n(const char* text, size_t) { return text; }
#define private public
""" + header + r"""
#undef private
GameStreamClient::GameStreamClient() = default;
static std::vector<std::function<void()>> requests, replies;
namespace brls {
void async(std::function<void()> f) { requests.push_back(f); }
void sync(std::function<void()> f) { replies.push_back(f); }
}
struct Settings {
    static Settings& instance() { static Settings s; return s; }
    bool sops() const { return true; }
    bool play_audio() const { return false; }
};
int gs_start_app(PSERVER_DATA server, PSTREAM_CONFIGURATION config, int id, bool, bool, int) {
    assert(server->address == server->serverInfo.address);
    if (id == 3) { gs_set_error("rejected"); return GS_FAILED; }
    server->currentGame = id;
    server->sessionUrl = std::make_shared<std::string>("url" + std::to_string(id));
    server->serverInfo.rtspSessionUrl = server->sessionUrl->c_str();
    server->bitrateClient = "client" + std::to_string(id);
    config->fps += id;
    return GS_OK;
}
int gs_pair(PSERVER_DATA server, char*, const std::atomic_bool*) {
    server->paired = true;
    server->serverCert = "test";
    server->pinnedKey = "paired";
    return GS_OK;
}
std::vector<foundation::Command> foundation::parseCommands(const std::string&) { return {}; }
int gs_applist(PSERVER_DATA server, PAPP_LIST*) {
    assert(server->pinnedKey == "paired");
    gs_set_error("list error");
    return GS_TIMEOUT;
}
int gs_app_boxart(PSERVER_DATA server, int, Data* data) {
    assert(server->pinnedKey == "paired");
    *data = Data(4);
    return GS_OK;
}
"""
    base += legacy[legacy.index("static thread_local std::string _gs_error"):legacy.index("int gs_unpair(")]
    base += "\n".join(method(data, sig) for sig in (
        "Data::Data(size_t", "Data::~Data()", "Data::Data(const Data&", "Data& Data::operator="))
    return base + "\n".join(method(code, sig) for sig in (
        "void rebind_server_info(", "std::shared_ptr<SERVER_DATA> GameStreamClient::streamServer(",
        "void GameStreamClient::start(const std::string&", "static std::string pair_error(",
        "void GameStreamClient::pair(const std::string&", "void GameStreamClient::cancel_pair(",
        "void GameStreamClient::applist(const std::string&",
        "void GameStreamClient::app_boxart(const std::string&")) + r"""
int main() {
    GameStreamClient client;
    // Force overlapping writes with non-SSO messages, then reuse fresh threads.
    gs_set_error("main");
    for (int run = 0; run < 8; ++run) {
        std::atomic<int> written{0};
        auto worker = [&](char tag) {
            assert(gs_error() == "Unknown error...");
            const std::string message(1024, tag);
            gs_set_error(message);
            ++written;
            while (written.load() < 2) std::this_thread::yield();
            assert(gs_error() == message);
            gs_set_error("");
            assert(gs_error() == "Unknown error...");
            gs_set_error(message);
        };
        std::thread a(worker, 'a'), b(worker, 'b');
        a.join();
        b.join();
        assert(gs_error() == "main");
    }
    const std::string address = "test";
    auto& server = client.m_server_data[address];
    server.address = address;
    server.pinnedKey = "pin";
    rebind_server_info(server);
    STREAM_CONFIGURATION cfg{};
    cfg.fps = 30;
    int count = 0;
    client.start(address, cfg, 1, [&](auto result) {
        assert(result.code() == GS_CANCELLED);
        ++count;
    });
    cfg.fps = 58;
    client.start(address, cfg, 2, [&](auto result) {
        assert(result.isSuccess() && result.value().fps == 60);
        ++count;
    });
    std::thread(requests.at(1)).join();
    assert(server.currentGame == 0);
    replies.at(0)();
    std::thread(requests.at(0)).join();
    replies.at(1)();
    assert(count == 2 && server.currentGame == 2);
    assert(server.bitrateClient == "client2" && *server.sessionUrl == "url2");
    client.start(address, cfg, 3, [&](auto result) {
        assert(result.error() == "rejected");
        ++count;
    });
    std::thread(requests.at(2)).join();
    gs_set_error("another job");
    replies.at(2)();
    assert(count == 3 && server.currentGame == 2);
    client.start(address, cfg, 4, [&](auto result) {
        assert(result.code() == GS_CANCELLED);
        ++count;
    });
    std::thread(requests.at(3)).join();
    server.pinnedKey = "replacement";
    replies.at(3)();
    assert(count == 4 && server.currentGame == 2);
    client.pair(address, "", [&](auto result) { assert(result.code() == GS_CANCELLED); ++count; });
    std::thread(requests.at(4)).join();
    client.cancel_pair();
    replies.at(4)();
    assert(!server.paired && server.pinnedKey == "replacement");
    client.pair(address, "", [&](auto result) { assert(result.isSuccess()); ++count; });
    std::thread(requests.at(5)).join();
    assert(!server.paired);
    replies.at(5)();
    assert(server.paired && server.pinnedKey == "paired" && server.serverCert == "test");
    client.applist(address, [&](auto result) {
        assert(result.code() == GS_TIMEOUT && result.error() == "list error");
        ++count;
    });
    client.app_boxart(address, 1, [&](auto result) { assert(result.value().size() == 4); ++count; });
    server.pinnedKey = "refreshed";
    std::thread(requests.at(6)).join();
    std::thread(requests.at(7)).join();
    replies.at(7)();
    replies.at(6)();
    assert(gs_error() == "another job" && count == 8);
}
"""

def main():
    src = ROOT / "app/src"
    client = (src / "streaming/GameStreamClient.hpp").read_text()
    result = client[client.index("template <typename T> struct GSResult"):client.index("//struct Host;")]
    session = (src / "streaming/MoonlightSession.cpp").read_text()
    start = method(session, "void MoonlightSession::start(")
    start = 'void MoonlightSession::start(ServerCallback<bool> callback) {\n' + start[start.rindex("#if", 0, start.index("    auto launch =")):]
    stop = method(session, "void MoonlightSession::stop(")
    with tempfile.TemporaryDirectory() as folder:
        check(reconnect_fixture(src), Path(folder), "switch-reconnect")
        check(touch_fixture(src), Path(folder), "switch-touch")
        check(launch_fixture(src), Path(folder), "launch-queue")
        ended = method(session, "void MoonlightSession::handle_connection_terminated(")
        check(fixture + result + stubs + start + stop + ended + scenarios,
              Path(folder), "connection")

if __name__ == "__main__":
    main()
