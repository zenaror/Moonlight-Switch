"""Run the Switch Foundation menu callbacks without graphics or a host."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
fixture = r"""
#include <cassert>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "switch/HostOptions.hpp"
namespace switch_settings { constexpr int precisionPad = -1; }

namespace foundation {
enum class AbrMode { Off, Balanced, Quality, LowLatency };
struct Command { std::string label, id; };
struct State { AbrMode mode = AbrMode::Off; int base = 10100, limit = 100000; };
}
static unsigned effects;
static bool ready;
static std::function<void()> afterFade;
static std::function<void(int)> chooseRate;
static std::string operator""_i18n(const char* text, size_t) { return text; }
namespace fmt {
template <class... Args> std::string format(const char* pattern, Args...) { return pattern; }
}
namespace brls {
struct View {
    std::function<bool(View*)> click;
    std::function<void(int)> select;
    virtual ~View() = default;
    void registerClickAction(std::function<bool(View*)> fn) { click = fn; }
    std::string title, detail;
    void setText(std::string value) { title = value; }
    void setDetailText(std::string value) { detail = value; }
    void removeFromSuperView(bool) {}
    void init(std::string, bool, std::function<void(bool)> fn) { select = fn; }
    void init(std::string, std::vector<std::string>, int, std::function<void(int)> fn,
              std::function<void(int)> done = {}) { select = done ? done : fn; }
};
using DetailCell = View;
using BooleanCell = View;
using SelectorCell = View;
struct Box : View {
    std::map<std::string, View> cells;
    View* getView(const char* name) { return &cells[name]; }
    void inflateFromXMLRes(const char*) {}
    void dismiss(std::function<void()> fn) { assert(!afterFade); afterFade = fn; }
};
struct Dropdown : View {
    Dropdown(std::string title, std::vector<std::string> labels, std::function<void(int)>,
             int index, std::function<void(int)> done) {
        assert(title == "settings/abr" && index == 0);
        assert((labels == std::vector<std::string>{"settings/abr_off", "settings/abr_balanced",
                                                   "settings/abr_quality", "settings/abr_latency"}));
        chooseRate = done;
    }
};
struct Dialog {
    explicit Dialog(std::string) {}
    void addButton(std::string, std::function<void()>) {}
    void open() { assert(false); }
};
struct Activity { std::unique_ptr<View> view; explicit Activity(View* v) : view(v) {} };
struct Application {
    static void pushActivity(Activity* activity) { delete activity; }
    static void notify(std::string) { assert(false); }
};
}
using namespace brls;
namespace option_help { void foundation(brls::View&) {} }
struct MoonlightSession {
    bool live = true, sleeping = false;
    uint64_t gen = 7;
    static MoonlightSession* activeSession() { static MoonlightSession session; return &session; }
    bool is_active() const { return live; }
    bool is_suspended() const { return sleeping; }
    uint64_t generation() const { return gen; }
};
struct Settings {
    static Settings instance() { return {}; }
    int bitrate() const { return 10100; }
};
void showBitrateDialog(foundation::State, int, std::function<void(int)> fn) { chooseRate = fn; }
bool foundationMicReady() { return ready; }
namespace headset {
enum State { Off, Muted, Live };
State state() { return Off; }
int gainDb() { return 0; }
void setGainDb(int) { ++effects; }
void select(State) { ++effects; }
}
struct MoonlightInputManager {
    bool precision = false;
    static MoonlightInputManager& instance() { static MoonlightInputManager pad; return pad; }
    void releasePad() { ++effects; }
    void setZoom(int) {}
};
struct StreamingView {
    bool bitratePending = false;
    uint64_t controlGeneration = 7;
    struct App { std::vector<foundation::Command> commands; };
    App getApp() { return {}; }
    int getHost() { return 1; }
    void checkCommands(foundation::Command) { assert(false); }
    void prepareHeadset() { ++effects; }
    void setTouchMode(int mode) { assert(mode == -1); ++effects; }
    void setGain(int db) { assert(db == -15); ++effects; }
    bool automaticFec() { return false; }
    void reconnectFec(bool) { ++effects; }
    int activeHeight() { return 720; }
    int activeFps() { return 60; }
    void reconnectProfile(int, int) { ++effects; }
    bool canRestoreProfile() { return true; }
    foundation::State rate;
    std::function<void()> refreshBitrate;
    foundation::State bitrateState() { return rate; }
    void selectAbrMode(foundation::AbrMode mode) {
        ++effects;
        rate.mode = mode;
        refreshBitrate();
    }
    void changeBitrateBase(int value) {
        ++effects;
        rate.base = value;
        refreshBitrate();
    }
};
struct GameStreamClient {
    bool foundationCandidate = true, paired = true;
    std::string bitrateClient = "test";
    static GameStreamClient& instance() { static GameStreamClient client; return client; }
    const GameStreamClient& server_data(int) const { return *this; }
};
constexpr unsigned FOUNDATION_PAD_FRAMES = 1;
unsigned LiGetHostFeatureFlags() { return 0; }
bool foundationMicAvailable() { return false; }
bool foundationFecActive() { return false; }
struct OptionsTab : View { explicit OptionsTab(StreamingView*) {} };
struct StreamToolsTab : View { StreamToolsTab(StreamingView*, bool, bool) {} };
struct LogoutTab : View { explicit LogoutTab(StreamingView*) {} };
struct Tabs {
    std::vector<std::string> titles;
    std::function<View*()> factory;
    void addTab(std::string name, std::function<View*()> create) {
        titles.push_back(name);
        if (name == "Foundation") factory = create;
    }
};
"""

tests = r"""
int main() {
    auto& session = *MoonlightSession::activeSession();
    {
        Tabs menu;
        StreamingView stream;
        session.live = false;
        addControls(&stream, &menu);
        assert(!menu.factory);
        assert((menu.titles == std::vector<std::string>{"streaming/options", "vplus/local_tools", "streaming/logout"}));
        menu = {};
        session.live = true;
        addControls(&stream, &menu);
        assert((menu.titles == std::vector<std::string>{"streaming/options", "Foundation", "Moonlight V+", "streaming/logout"}));
        std::unique_ptr<View> first(menu.factory());
        assert(first);
        ++session.gen;
        assert(!menu.factory());
        stream.controlGeneration = session.gen;
        GameStreamClient::instance().bitrateClient.clear();
        assert(!menu.factory());
        GameStreamClient::instance().bitrateClient = "new";
        std::unique_ptr<View> replacement(menu.factory());
        assert(replacement);
    }
    {
        session = {};
        StreamingView stream;
        stream.bitratePending = true;
        auto tab = std::make_unique<FoundationTab>(&stream, FoundationFeatures{true});
        auto* cell = tab->getView("adaptive_bitrate");
        assert(cell->click(cell) && !chooseRate);
        assert(cell->detail == "settings/abr_off");
        stream.rate.mode = foundation::AbrMode::Quality;
        stream.bitratePending = false;
        stream.refreshBitrate();
        assert(cell->detail == "settings/abr_quality");
        assert(tab->getView("runtime_bitrate")->title == "settings/abr_base");
        tab.reset();
        stream.refreshBitrate(); // late completion after the tab was closed
    }
    for (const std::string name : {"runtime_fps", "runtime_resolution", "runtime_fec",
                                   "runtime_mic", "prepare", "mic_gain", "precision_pad",
                                   "restore_profile", "runtime_bitrate", "adaptive_bitrate"}) {
        for (int stage = 0; stage < 6; ++stage) {
            session = {};
            effects = 0;
            ready = name != "prepare";
            StreamingView stream;
            auto tab = std::make_unique<FoundationTab>(&stream, FoundationFeatures{true,true,true,true,true});
            auto* cell = tab->getView(name == "prepare" ? "runtime_mic" : name.c_str());
            auto select = cell->select;
            auto click = cell->click;
            if (name == "runtime_bitrate" || name == "adaptive_bitrate") {
                assert(click && click(cell) && chooseRate);
                select = chooseRate;
                chooseRate = {};
            }
            if (stage == 1) session.live = false;
            if (stage == 2) ++session.gen;  // before the next render
            if (stage == 3) session.sleeping = true;
            if (stage == 4) tab.reset();
            if (stage == 5 && (name == "runtime_mic" || name == "mic_gain" ||
                              name == "precision_pad" || name == "runtime_bitrate" ||
                              name == "adaptive_bitrate")) continue;
            if (name == "restore_profile") assert(click && click(nullptr));
            else select(name == "runtime_fps" ? 0 : name == "runtime_bitrate" ? 12100 : 1);
            if (stage == 5) ++session.gen;  // picker closed, overlay still fading
            if (afterFade) {
                tab.reset();  // a legitimate dismissal may delete the tab first
                auto fn = std::move(afterFade);
                afterFade = {};
                fn();
            }
            assert(effects == unsigned(stage == 0));
        }
    }
}
"""


def main():
    source = (root / "app/src/ingame_overlay_view.cpp").read_text()
    start = source.index("struct FoundationFeatures {")
    menu = source[start:source.index("} // namespace", start)]
    start = source.index("    tabs->addTab(", source.index("IngameOverlay::IngameOverlay("))
    menu += "\nvoid addControls(StreamingView* streamView, Tabs* tabs) {\n"
    menu += source[start:source.index("    addGestureRecognizer(", start)] + "}\n"
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "overlay-session"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:],
                        "-DPLATFORM_SWITCH", "-I" + str(root / "app/src"), "-x", "c++", "-", "-o", str(binary)],
                       input=fixture + menu + tests, text=True, check=True)
        subprocess.run([str(binary)], check=True)
    print("PASS overlay-session")


if __name__ == "__main__":
    main()
