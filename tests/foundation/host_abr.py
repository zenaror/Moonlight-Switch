"""Run the Switch ABR launch and completion paths across separate client sessions."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method

fixture = r"""
#include "foundation/Abr.hpp"
#include "streaming/switch/GameProfiles.hpp"
#include <cassert>
#include <functional>
#include <utility>
#include <vector>
using namespace foundation;
namespace game {
std::unique_ptr<Profiles> store;
Profiles& profiles() { return *store; }
Profile defaults() { return {-1, 100, 60, 10000, true}; }
}
struct Application {
    static constexpr int windowHeight = 1080;
    static inline std::string last;
    static void notify(std::string key) { last = key; }
};
std::string operator""_i18n(const char* key, size_t) { return key; }
#define ASYNC_TOKEN this
#define ASYNC_RETAIN
#define ASYNC_RELEASE
namespace brls {
using ::Application;
std::function<void()> completion;
void async(std::function<void()> fn) { fn(); }
void sync(std::function<void()> fn) { assert(!completion); completion = fn; }
void finish() { assert(completion); std::exchange(completion, {})(); }
}
struct Channel : AbrChannel {
    bool refuseStop = false, refuseTarget = false;
    bool setTarget(int) override { return !refuseTarget; }
    std::string configure(const std::string& json) override {
        if (json == R"({"enabled":false})")
            return refuseStop ? "{}" : R"({"success":true,"enabled":false})";
        return R"({"success":true,)" + json.substr(1);
    }
    HttpReply feedback(const std::string&) override { return {}; }
};
std::shared_ptr<AbrChannel> foundation::makeAbrChannel(const Endpoint&) {
    return std::make_shared<Channel>();
}
struct SERVER_DATA {
    bool paired = true, foundationCandidate = true;
    int currentGame = 0, httpsPort = 47984;
    std::string address = "local", profileId = "one", pinnedKey, bitrateClient = "test";
    AbrCapabilities abrCapabilities{true, 20000};
    std::string route() const { return address; }
};
struct GameStreamClient {
    SERVER_DATA data;
    static GameStreamClient& instance() { static GameStreamClient c; return c; }
    SERVER_DATA server_data(int) { return data; }
};
struct Session {
    game::Profile initial;
    int gen = 1;
    bool active = true;
    bool is_active() const { return active; }
    int generation() const { return gen; }
    struct Config { int bitrate; };
    Config requested_config() const { return {initial.height ? initial.kbps : 10000}; }
    void setInitialProfile(game::Profile p, bool, int) { initial = p; }
    const game::Profile& initialProfile() const { return initial; }
    void setBitrateBase(int kbps, AbrMode mode) { initial.kbps = kbps; initial.mode = mode; }
};
struct StreamingView {
    struct App { int app_id = 1; std::vector<int> commands; bool menuKnown = false; } app;
    int host = 1;
    Session storage, *session = &storage;
    game::Launch launch;
    bool aimChanged = false, terminated = false, rememberProfile = false, bitratePending = false;
    std::string abrHost;
    std::function<void()> refreshBitrate;
    void setAim(vplus::Aim) {}
    void resetAdaptiveWindow() {}
    bool adaptiveEnabled() const { return abr.mode != AbrMode::Off; }
    void prepareProfiles(const SERVER_DATA& server);
    void selectAbrMode(AbrMode mode);
    void changeBitrateBase(int base);
    /* declarations */
    void start(int id) {
        app.app_id = id;
        const auto& data = GameStreamClient::instance().data;
        prepareProfiles(data);
        /* startup */
        if (bitratePending) brls::finish();
    }
};
"""

scenarios = r"""
int main(int argc, char** argv) {
    assert(argc == 2);
    auto reload = [&] { game::store = std::make_unique<game::Profiles>(argv[1]); };
    reload();
    auto& host = GameStreamClient::instance().data;
    auto old = game::defaults();
    old.kbps = 6000;
    old.mode = AbrMode::Quality;
    assert(game::profiles().save("one", 1, old));
    StreamingView first;
    first.start(1);
    assert(!first.adaptiveEnabled() && !game::profiles().hostAbr("one"));
    first.selectAbrMode(AbrMode::Balanced);
    assert(!game::profiles().hostAbr("one")); // still awaiting the UI completion
    brls::finish();
    assert(first.abr.remote && !first.rememberProfile);
    reload();
    assert(game::profiles().hostAbr("one") == AbrMode::Balanced);
    assert(game::profiles().find("one", 1)->kbps == 6000);
    assert(game::profiles().find("one", 1)->mode == AbrMode::Balanced);
    host.currentGame = 1;
    StreamingView resume;
    resume.start(1);
    assert(resume.abr.mode == AbrMode::Balanced && resume.abr.remote && resume.abr.base == 10000);
    host.currentGame = 0;
    host.address = "remote";
    StreamingView other;
    other.start(2);
    assert(other.abr.mode == AbrMode::Balanced && other.abr.remote);
    other.changeBitrateBase(8500);
    brls::finish();
    assert(other.abr.base == 8500 && !game::profiles().find("one", 2));
    StreamingView once;
    once.launch = {"one", host.route(), game::defaults(), 3000, 1080};
    once.start(2);
    assert(!once.adaptiveEnabled() && once.abr.base == 3000);
    host.profileId = "two";
    StreamingView separate;
    separate.start(1);
    assert(!separate.adaptiveEnabled());
    separate.selectAbrMode(AbrMode::LowLatency);
    brls::finish();
    host.profileId = "one";
    StreamingView stale;
    stale.start(1);
    stale.selectAbrMode(AbrMode::Quality);
    ++stale.storage.gen;
    brls::finish();
    assert(game::profiles().hostAbr("one") == AbrMode::Balanced);
    StreamingView failure;
    failure.start(1);
    failure.submitBitrate([](auto&, auto&) { return false; });
    brls::finish();
    assert(!failure.adaptiveEnabled() && game::profiles().hostAbr("one") == AbrMode::Balanced);
    StreamingView last;
    last.launch = {"one", host.route(), old};
    last.start(1);
    assert(last.abr.base == 6000 && last.abr.mode == AbrMode::Balanced);
    auto& channel = static_cast<Channel&>(*last.abrChannel);
    channel.refuseStop = true;
    last.selectAbrMode(AbrMode::Off);
    brls::finish();
    assert(last.adaptiveEnabled() && game::profiles().hostAbr("one") == AbrMode::Balanced);
    channel.refuseStop = false;
    channel.refuseTarget = true;
    last.abr.target = 7100;
    last.selectAbrMode(AbrMode::Off); // stop confirmed, restoring the base failed
    brls::finish();
    reload();
    assert(game::profiles().hostAbr("one") == AbrMode::Off);
    assert(game::profiles().hostAbr("two") == AbrMode::LowLatency);
    assert(game::profiles().find("one", 1)->mode == AbrMode::Off);
    StreamingView off;
    off.launch = {"one", host.route(), old};
    off.start(1);
    assert(!off.adaptiveEnabled() && off.abr.base == 6000);
    host.profileId = "two";
    host.paired = false;
    StreamingView unknown;
    unknown.start(1);
    assert(!unknown.adaptiveEnabled());
    host.paired = true;
    StreamingView checked;
    checked.start(1);
    checked.submitBitrate([](auto&, auto&) { return false; });
    brls::finish();
    assert(game::profiles().hostAbr("two") == AbrMode::LowLatency);
    checked.selectAbrMode(AbrMode::Off);
    assert(!brls::completion && game::profiles().hostAbr("two") == AbrMode::Off);
}
"""


def main():
    src = (ROOT / "app/src/streaming_view.cpp").read_text()
    header = (ROOT / "app/include/streaming_view.hpp").read_text()
    declarations = header[header.index("    enum class BitrateRequest"):header.index("    uint32_t lastReceived")]
    startup = src[src.index("        abr = foundation::AbrState("):src.index("\n    }\n    if (headset::state()")]
    methods = method(src, "bool StreamingView::rememberAbrMode(") + "\n"
    methods += "\n".join(method(src, "void StreamingView::" + name + "(") for name in
                        ("prepareProfiles", "selectAbrMode", "changeBitrateBase", "changeBitrate", "submitBitrate"))
    code = fixture.replace("/* declarations */", declarations).replace("/* startup */", startup)
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "host-abr"
        subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", *sys.argv[1:], "-DPLATFORM_SWITCH",
                        "-Iapp/src", "app/src/streaming/switch/GameProfiles.cpp", "app/src/foundation/Abr.cpp",
                        "app/src/foundation/NetworkProbe.cpp", "-x", "c++", "-", "-l:libjansson.so.4",
                        "-o", str(binary)], input=code + methods + scenarios, text=True, check=True)
        subprocess.run([str(binary), folder], check=True)
    print("PASS host ABR across launches, resume, games, routes, late replies and explicit Off")


if __name__ == "__main__":
    main()
