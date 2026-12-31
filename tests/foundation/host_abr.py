"""Run Switch host preference and ABR paths across separate client sessions."""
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
#include "streaming/switch/StreamPreferences.hpp"
#include <cassert>
#include <functional>
#include <map>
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
using switch_settings::Option;
struct Settings {
    std::map<std::string, switch_settings::HostOptions> options;
    static Settings& instance() { static Settings settings; return settings; }
    switch_settings::HostOptions host_options(int) { return options[GameStreamClient::instance().data.profileId]; }
    void save_stream_options(int, const switch_settings::HostOptions& value) {
        options[GameStreamClient::instance().data.profileId] = value;
    }
};
bool fecAvailable = true;
bool foundationFecActive() { return fecAvailable; }
constexpr unsigned FOUNDATION_PAD_FRAMES = 32;
unsigned padFlags = FOUNDATION_PAD_FRAMES;
unsigned LiGetHostFeatureFlags() { return padFlags; }
namespace headset {
int gain = 0;
void setGainDb(int value) { gain = value; }
// No capture operation is available when restoring user settings.
}
struct MoonlightInputManager {
    static MoonlightInputManager& instance() { static MoonlightInputManager m; return m; }
    float zoom = 0;
    bool precision = false, contact = false;
    vplus::Aim aim;
    void releasePad() { contact = false; }
    void setZoom(float value) { zoom = value; assert(!zoom || !precision); }
    void setAim(const vplus::Aim& value) { aim = value; }
};
struct Session {
    game::Profile initial;
    int gen = 1;
    bool active = true;
    bool is_active() const { return active; }
    unsigned generation() const { return gen; }
    struct Config { int bitrate; };
    int height = 0, fps = 0;
    bool manual = false;
    void keepManualRate() { manual = true; }
    void setHostDisplay(int h, int f) { if (h) height = h; if (f) fps = f; }
    int stream_height() const { return height ? height : initial.displayHeight(1080); }
    int stream_fps() const { return fps ? fps : initial.fps; }
    bool hasProfileOverride() const { return height || fps; }
    bool automaticFec() const { return initial.automaticFec; }
    void reconnectFec(bool value) { ++gen; initial.automaticFec = value; }
    void reconnectProfile(int h, int f) {
        ++gen;
        if (!h && !f) height = fps = 0;
        if (h) height = h;
        if (f) fps = f;
    }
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
    bool terminated = false, rememberProfile = false, bitratePending = false;
    std::string foundationHost;
    std::function<void()> refreshBitrate;
    vplus::Aim legacyAim;
    unsigned controlGeneration = 1;
    vplus::Aim motion;
    vplus::Preferences preferences;
    std::string statsText;
    void refreshWheel() {}
    void reloadHostTools();
    void restoreTouchMode();
    void setAim(const vplus::Aim& value);
    void setTools(const vplus::Preferences& value);
    void setTouchMode(int mode);
    void setGain(int db);
    void reconnectProfile(int height, int fps);
    void reconnectFec(bool automatic);
    /* video declarations */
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
    assert(other.abr.base == 8500 && other.storage.manual && !game::profiles().find("one", 2));
    auto& options = Settings::instance().options["one"];
    assert(options[Option::Bitrate] == 8500);
    other.reconnectProfile(0, 30);
    assert(!options[Option::Fps]); // only after negotiating the new stream
    other.confirmVideo();
    assert(options[Option::Fps] == 30 && !options[Option::Height]);
    other.controlGeneration = other.session->generation();
    other.reconnectProfile(720, 0);
    other.confirmVideo();
    assert(options[Option::Height] == 720);
    other.controlGeneration = other.session->generation();
    other.reconnectFec(true);
    other.confirmVideo();
    assert(options[Option::Fec] == 1);
    host.currentGame = 2;
    StreamingView shortcut;
    shortcut.start(5); // favorite resumed an already running game
    assert(shortcut.session->stream_height() == 720 && shortcut.session->stream_fps() == 30);
    assert(shortcut.session->automaticFec() && shortcut.abr.base == 8500 && shortcut.abr.remote);
    assert(shortcut.session->initial.height == -1 && !shortcut.rememberProfile);
    host.currentGame = 0;
    StreamingView rejected;
    rejected.start(7);
    rejected.reconnectProfile(1080, 0);
    rejected.storage.height = 720; // host did not honor the requested height
    rejected.confirmVideo();
    rejected.controlGeneration = rejected.session->generation();
    rejected.reconnectProfile(0, 60);
    ++rejected.storage.gen; // replacement connection
    rejected.confirmVideo();
    rejected.controlGeneration = rejected.session->generation();
    rejected.reconnectFec(false);
    fecAvailable = false;
    rejected.confirmVideo();
    fecAvailable = true;
    assert(options[Option::Fps] == 30 && options[Option::Height] == 720 && options[Option::Fec] == 1);
    const auto saved = options;
    StreamingView slower;
    slower.launch = {"one", host.route(), game::defaults(), 2000, 1080};
    slower.start(3);
    assert(slower.launch.temporaryDisplay && slower.abr.base == 2000 && !slower.adaptiveEnabled());
    assert(slower.session->stream_height() == 540 && !slower.session->hasProfileOverride());
    assert(options.values == saved.values);
    StreamingView restore;
    restore.start(3);
    restore.reconnectProfile(0, 0);
    restore.confirmVideo();
    assert(!options[Option::Fps] && !options[Option::Height] && options[Option::Fec] == 1);
    assert(options[Option::Bitrate] == 8500 && game::profiles().hostAbr("one") == AbrMode::Balanced);
    StreamingView once;
    once.launch = {"one", host.route(), game::defaults(), 3000, 1080};
    once.start(2);
    assert(!once.adaptiveEnabled() && once.abr.base == 3000);
    host.profileId = "two";
    StreamingView separate;
    separate.start(1);
    assert(!separate.adaptiveEnabled() && !separate.session->automaticFec() && separate.abr.base == 10000);
    separate.selectAbrMode(AbrMode::LowLatency);
    brls::finish();
    host.profileId = "one";
    StreamingView stale;
    stale.start(1);
    stale.selectAbrMode(AbrMode::Quality);
    ++stale.storage.gen;
    brls::finish();
    assert(game::profiles().hostAbr("one") == AbrMode::Balanced);
    StreamingView rate;
    rate.start(2);
    rate.changeBitrateBase(15000);
    ++rate.storage.gen;
    brls::finish();
    assert(options[Option::Bitrate] == 8500);
    StreamingView failure;
    failure.start(1);
    failure.submitBitrate([](auto&, auto&) { return false; });
    brls::finish();
    assert(!failure.adaptiveEnabled() && game::profiles().hostAbr("one") == AbrMode::Balanced);
    StreamingView last;
    last.launch = {"one", host.route(), old};
    last.start(1);
    assert(last.abr.base == 8500 && last.abr.mode == AbrMode::Balanced);
    assert(game::profiles().find("one", 1)->kbps == 6000);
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
    assert(!off.adaptiveEnabled() && off.abr.base == 8500);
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
    auto& next = Settings::instance().options["two"];
    next[Option::Fps] = 30;
    host.currentGame = 3;
    StreamingView preset;
    preset.start(3);
    assert(preset.abr.base == 10000 && preset.session->stream_fps() == 30);
    next[Option::Height] = 720;
    StreamingView scaled;
    scaled.start(3);
    assert(scaled.abr.base == 5000 && scaled.session->stream_height() == 720);
    next[Option::Bitrate] = 25000;
    StreamingView limited;
    limited.start(3);
    assert(limited.abr.base == 20000 && next[Option::Bitrate] == 25000);
    host.profileId = "three";
    StreamingView same;
    same.start(3);
    same.reconnectProfile(1080, 0);
    same.reconnectProfile(0, 60);
    same.reconnectFec(false);
    same.changeBitrateBase(10000);
    const auto& pinned = Settings::instance().options["three"];
    assert(same.storage.gen == 1 && !same.pendingVideo && !brls::completion);
    assert(pinned[Option::Height] == 1080 && pinned[Option::Fps] == 60);
    assert(pinned[Option::Fec] == 0 && pinned[Option::Bitrate] == 10000);
    auto& input = MoonlightInputManager::instance();
    same.setGain(6);
    same.setGain(9); // not a menu value
    same.setTouchMode(2);
    assert(input.zoom == 1.5f && !input.precision);
    same.setTouchMode(-1);
    assert(input.zoom == 0 && input.precision);
    same.setAim({vplus::AimMode::Stick, 150, 3, vplus::HorizontalAxis::Y});
    same.setTools({2, vplus::Low, true,
        {vplus::Action::Zoom, vplus::Action::Mouse, vplus::Action::Aim, vplus::Action::Mute}});
    const auto before = pinned;
    host.currentGame = 0;
    host.address = "local";
    input.contact = true;
    padFlags = 0;
    StreamingView reloaded;
    reloaded.start(4);
    assert(headset::gain == 6 && !input.precision && !input.contact && pinned.values == before.values);
    assert(input.aim.sensitivity == 150 && input.aim.mode == vplus::AimMode::Stick);
    assert(input.aim.invert == 3 && input.aim.horizontalAxis == vplus::HorizontalAxis::Y);
    assert(reloaded.preferences.corner == 2 && reloaded.preferences.metrics == vplus::Low);
    assert(reloaded.preferences.wheel && reloaded.preferences.actions == same.preferences.actions);
    padFlags = FOUNDATION_PAD_FRAMES;
    reloaded.restoreTouchMode();
    assert(input.precision && input.zoom == 0);
    reloaded.setTouchMode(3);
    assert(!input.precision && input.zoom == 2);
    reloaded.setTouchMode(9);
    assert(pinned[Option::TouchMode] == 3);
    host.profileId = "four";
    StreamingView isolated;
    isolated.start(4);
    assert(headset::gain == 0 && !input.precision && input.zoom == 0);
    assert(input.aim.mode == vplus::AimMode::Native && !isolated.preferences.wheel);
    host.profileId = "three";
    host.foundationCandidate = false;
    StreamingView local;
    local.start(3);
    assert(!local.session->hasProfileOverride() && !local.session->automaticFec() && !local.adaptiveEnabled());
    assert(headset::gain == 0 && input.zoom == 2 && local.preferences.wheel);
}
"""


def main():
    src = (ROOT / "app/src/streaming_view.cpp").read_text()
    header = (ROOT / "app/include/streaming_view.hpp").read_text()
    declarations = header[header.index("    enum class BitrateRequest"):header.index("    uint32_t lastReceived")]
    startup = src[src.index("        confirmVideo();"):src.index("        const auto data =", src.index("        confirmVideo();"))]
    startup += src[src.index("        abr = foundation::AbrState("):src.index("\n    }\n    if (headset::state()")]
    methods = method(src, "bool StreamingView::rememberAbrMode(") + "\n"
    methods += "\n".join(method(src, "void StreamingView::" + name + "(") for name in
                        ("prepareProfiles", "selectAbrMode", "changeBitrateBase", "changeBitrate", "submitBitrate",
                         "saveOption", "reconnectFec", "reconnectProfile", "confirmVideo"))
    video = header[header.index("    void saveOption("):header.index("    bool collectingPresented")]
    tools = (ROOT / "app/src/views/stream_tools.cpp").read_text()
    methods += "\n" + "\n".join(method(tools, "void StreamingView::" + name + "(") for name in
                               ("reloadHostTools", "restoreTouchMode", "setTouchMode", "setGain", "setAim", "setTools"))
    code = fixture.replace("/* declarations */", declarations).replace("/* startup */", startup)
    code = code.replace("/* video declarations */", video)
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "host-abr"
        subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", *sys.argv[1:], "-DPLATFORM_SWITCH",
                        "-Iapp/src", "app/src/streaming/switch/GameProfiles.cpp", "app/src/foundation/Abr.cpp",
                        "app/src/foundation/NetworkProbe.cpp", "-x", "c++", "-", "-l:libjansson.so.4",
                        "-o", str(binary)], input=code + methods + scenarios, text=True, check=True)
        subprocess.run([str(binary), folder], check=True)
    print("PASS host video, ABR, gain, touchpad and V+ across games, routes, resume, refusals and reset")


if __name__ == "__main__":
    main()
