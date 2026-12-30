"""Run the Switch-specific profile restart path with the upstream session fixture."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import FIXTURE, ROOT, method, stripped_header

stubs = r"""
#include <memory>
#include "switch/BitratePreset.hpp"
#include "switch/DecoderInput.hpp"
#include "switch/StreamStart.hpp"
#include "../foundation/VideoProgress.h"
void LiInterruptConnection() { assert(false); }
struct Application {
    static inline int windowWidth = 1280, windowHeight = 720;
    static void notify(const std::string&) { assert(false); }
};
std::string operator""_i18n(const char* key, size_t) { return key; }
struct Settings {
    static Settings& instance() { static Settings s; return s; }
    int height=540, scale=100, rate=60;
    bool automatic=true;
    bool auto_adjust_bitrate() const { return automatic; }
    int resolution() const { return height; }
    int native_resolution_scale() const { return scale; }
    int fps() const { return rate; }
};
constexpr int CONN_STATUS_POOR = 1;
namespace headset { void stop() {} bool failed() { return false; } }
void foundationMicRequest(bool) {}
bool offersFec = true;
bool foundationFecActive() { return offersFec; }
namespace brls {
using ::Application;
std::function<void()> pending;
void delay(long ms, const std::function<void()>& callback) {
    assert(ms >= 500 && ms < 1000 && !pending);
    pending = callback;
}
void expire() { auto f=pending; pending={}; f(); }
}
"""

scenarios = r"""
static int startError = GS_OK;
void MoonlightSession::start(ServerCallback<bool> cb, bool sunshine) {
    ++starts;
    m_is_sunshine = sunshine;
    if (startError != GS_OK) {
        cb(GSResult<bool>::failure("raw server text", startError));
        return;
    }
    connection_started();
    cb(GSResult<bool>::success(true));
}
static void checkBitratePreset() {
    using foundation::AbrMode;
    auto& global = Settings::instance();
    global = {-1, 100, 60};
    MoonlightSession s("host", 1);
    auto apply = [&](int lines, int fps, int expected) {
        s.m_config = {lines * 16 / 9, lines, fps, 0};
        s.applyBitratePreset();
        assert(s.requested_config().bitrate == expected);
        assert(s.currentProfile().kbps == expected);
    };
    const game::Profile saved{-1, 100, 60, 10100, true};
    s.setInitialProfile(saved);
    apply(720, 60, 10100); // Keep the saved manual rate on launch.
    apply(1080, 60, 20000);
    s.setBitrateBase(12700, AbrMode::Off);
    apply(1080, 60, 12700); // FEC, headset or recovery without a size change.
    apply(1080, 30, 10000);
    apply(720, 30, 5000);
    apply(720, 40, 7000);
    apply(720, 60, 10000);
    for (auto mode : {AbrMode::Quality, AbrMode::Balanced, AbrMode::LowLatency}) {
        s.setBitrateBase(8100, mode);
        apply(1080, 60, 8100);
        apply(720, 30, 8100);
        assert(s.initialProfile().mode == mode);
    }
    s.setBitrateBase(9700, AbrMode::Off);
    global.automatic = false;
    apply(1080, 60, 9700);
    global.automatic = true;
    apply(1080, 60, 9700);
    apply(720, 60, 10000);
    s.setInitialProfile(saved, false, 14000);
    apply(720, 60, 10100);
    apply(1080, 60, 14000);
    s.setInitialProfile({720, 100, 60, 3500, true}, true);
    apply(720, 60, 3500);
    apply(1080, 60, 3500);
    assert(global.height == -1 && global.rate == 60 && global.scale == 100);
    global = {};
}
static void failure(bool decoder) {
    std::thread([=] {
        if (decoder) MoonlightSession::requestRestart();
        else MoonlightSession::connection_terminated(-101); // packets but no full frame
    }).join();
    brls::drain();
    brls::drain();
}
static void frames(MoonlightSession& s, int count, bool fresh) {
    freshFrame = fresh;
    while (count-- > 0) {
        fakeMs += 17;
        s.draw(nullptr, 1280, 720);
    }
}
static void rejectedDraws() {
    Settings::instance() = {};
    startError = GS_OK;
    drawOk = false;
    // Complete frames reach the queue but none reach the final draw.
    for (int fps : {30, 40, 60}) {
        MoonlightSession s("host", 1);
        s.connection_started();
        s.m_stream_fps = fps;
        const int before = starts;
        for (int i = 0; i < 3; ++i) {
            failure(i == 1);
            frames(s, fps, true);
            assert(s.m_auto_restarts == i + 1 && !s.m_recovery_frames);
            assert(!s.m_session_stats.video_render_stats.rendered_fps);
        }
        failure(false);
        assert(starts == before + 3 && s.is_terminated());
        s.stop(false);
    }
    {
        MoonlightSession s("host", 1);
        s.connection_started();
        const int before = starts;
        offersFec = false;
        frames(s, 800, true); // no Foundation timeout on another host
        offersFec = true;
        const auto beforeHidden = s.m_video_decoder->renderTicks;
        Application::windowWidth = 0;
        frames(s, 800, true); // no usable display during a mode transition
        assert(s.m_video_decoder->renderTicks == beforeHidden);
        Application::windowWidth = 1280;
        frames(s, 500, true);
        drawOk = true;
        frames(s, 1, false); // successful repaint interrupts rejection
        drawOk = false;
        frames(s, 500, true);
        frameAvailable = false;
        const auto beforeEmpty = s.m_video_decoder->renderTicks;
        frames(s, 700, false); // empty queue belongs to the decoder
        assert(s.m_video_decoder->renderTicks > beforeEmpty + 40);
        assert(s.m_video_decoder->renderTicks < beforeEmpty + 50);
        frameAvailable = true;
        frames(s, 500, true);
        fakeMs += 2000;
        frames(s, 500, true); // scheduler pause
        s.m_session_stats.video_render_stats.rendered_fps = 60;
        s.m_session_stats.video_decode_stats.network_dropped_frames = 17;
        s.m_last_stats_update_ms = fakeMs;
        const auto beforeSleep = s.m_video_decoder->renderTicks;
        s.set_suspended(true);
        frames(s, 900, true);
        assert(s.m_video_decoder->renderTicks == beforeSleep);
        s.set_suspended(false);
        assert(!s.m_last_stats_update_ms && !s.m_session_stats.video_render_stats.rendered_fps);
        assert(s.m_session_stats.video_decode_stats.network_dropped_frames == 17);
        assert(starts == before && !s.is_terminated());
        for (int attempt = 0; attempt < 4; ++attempt) {
            // 10 s of uninterrupted rejections with a live UI. An old
            // worker may also request recovery on the very last draw.
            frames(s, 1, true);
            for (int i = 0; i < 10; ++i) {
                fakeMs += 1000;
                if (i == 9) MoonlightSession::requestRestart();
                assert(starts == before + attempt);
                s.draw(nullptr,1280,720);
            }
            brls::drain();
            assert(starts == before + (attempt < 3 ? attempt+1 : 3));
            assert(s.is_terminated() == (attempt == 3));
        }
        assert(s.reconnectError() == GS_FAILED && !s.is_active());
    }
    drawOk = true;
}
static void stopDuringRecovery() {
    Settings::instance() = {};
    startError = GS_OK;
    for (bool quit : {false, true}) {
        for (int stage : {0, 1, 2}) {
            MoonlightSession s("host", 1);
            s.connection_started();
            const int before = starts;
            events.clear();
            // Stage 0: the menu stops before the main loop sees the failure.
            // Stage 1: recovery has started, with completion still queued.
            // Stage 2: the session was suspended while the request was queued.
            std::thread([] {
                MoonlightSession::requestRestart();
                MoonlightSession::connection_terminated(-101);
            }).join();
            if (stage == 2) s.set_suspended(true);
            if (stage != 0) brls::drain();
            if (stage == 2) {
                assert(s.m_restart_pending);
                s.set_suspended(false);
            }
            if (stage == 1) assert(s.is_active() && starts == before + 1);
            events.clear();
            allowQuit = quit;
            s.stop(quit);
            allowQuit = false;
            s.stop(!quit);
            brls::drain();
            brls::drain();
            frames(s, 2, false);
            assert(!s.is_active() && starts == before + (stage == 1));
            std::vector<std::string> expected;
            if (quit) expected.push_back("quit");
            expected.push_back("invalidate");
            expected.push_back("stop");
            assert(events == expected);
        }
    }
}
static void recovery() {
    Settings::instance() = {};
    startError = GS_OK;
    for (int fps : {30, 40, 60}) {
        MoonlightSession s("host", 1);
        s.connection_started();
        s.m_stream_fps = fps;
        const int before = starts;
        for (int i = 0; i < 3; ++i) {
            failure(i == 1);
            assert(s.is_active() && !s.is_terminated());
            frames(s, fps - 1, true);
            frames(s, 120, false); // repainting doesn't prove recovery
        }
        events.clear();
        failure(false);
        assert(starts == before + 3 && !s.is_active() && s.is_terminated());
        assert(s.reconnectError() == GS_FAILED);
        failure(true);
        s.stop(false);
        assert((events == std::vector<std::string>{"invalidate", "stop"}));
    }
    // Replenish the budget only on a single generation of new frames.
    MoonlightSession s("host", 1);
    s.connection_started();
    s.m_stream_fps = 40;
    for (int i = 0; i < 6; ++i) {
        failure(true);
        assert(s.is_active());
        frames(s, 40, true);
    }
    for (int i = 0; i < 3; ++i) failure(false);
    s.reconnectProfile(720, 60);
    brls::expire();
    brls::drain();
    for (int i = 0; i < 3; ++i) failure(true);
    assert(s.is_active());
    s.reconnectFec(true);
    failure(true);
    assert(s.is_active());
    const int before = starts;
    s.set_suspended(true);
    assert(s.m_video_decoder->outputSuspended);
    events.clear();
    for (int i = 0; i < 5; ++i) failure(i % 2);
    assert(events.empty() && s.m_restart_pending && !s.is_terminated());
    s.set_suspended(false);
    assert(!s.m_video_decoder->outputSuspended);
    frames(s, 1, false);
    brls::drain();
    assert(starts == before + 1 && s.is_active());
    // Two independent workers can report the same generation's failure.
    for (int i = 0; i < 3; ++i) {
        MoonlightSession::requestRestart();
        MoonlightSession::connection_terminated(-1);
        brls::drain();
        brls::drain();
    }
    assert(starts == before + 4 && s.is_active());
    MoonlightSession::connection_terminated(ML_ERROR_NO_VIDEO_TRAFFIC);
    brls::drain();
    assert(s.is_terminated() && s.reconnectError() == GS_OK);
    assert(s.termination_error() == ML_ERROR_NO_VIDEO_TRAFFIC);
    s.stop(false);
}
int main() {
    MoonlightSessionDecoderAndRenderProvider provider;
    MoonlightSession::set_provider(&provider);
    checkBitratePreset();
    {
        MoonlightSession s("host",1);
        s.setInitialProfile({-1, 75, 40, 6300, true, foundation::AbrMode::Quality, false});
        assert(!s.hasProfileOverride() && !s.canRestoreProfile() && s.currentProfile().height == -1);
        s.setBitrateBase(7100, foundation::AbrMode::Balanced);
        s.connection_started();
        s.reconnectProfile(0,0);
        s.reconnectProfile(720,120);
        s.reconnectProfile(2160,60);
        assert(!s.hasProfileOverride() && !brls::pending && !starts);
        // common-c starts the new connection in OK and only reports changes.
        // A clean reconnect need never receive an explicit OK callback.
        s.connection_status_update(CONN_STATUS_POOR);
        assert(s.connection_status_is_poor());
        s.m_last_stats_update_ms = 4321;
        s.m_session_stats.video_decode_stats.network_dropped_frames = 123;
        s.reconnectProfile(720,60);
        assert(!s.is_active() && !starts && brls::pending);
        brls::expire();
        brls::drain();
        assert(starts == 1 && s.is_active());
        assert(s.hasProfileOverride() && s.profileHeight == 720 && s.profileFps == 60);
        assert(s.currentProfile().height == 720 && s.currentProfile().fps == 60);
        assert(s.currentProfile().kbps == 7100 && s.currentProfile().mode == foundation::AbrMode::Balanced);
        assert(s.initialProfile().height == -1 && s.initialProfile().fps == 40);
        auto& global = Settings::instance();
        global = {1440, 100, 60};
        assert(s.canRestoreProfile());
        global = {-1, 200, 120};
        assert(s.canRestoreProfile());
        global = {};
        assert(!s.connection_status_is_poor());
        assert(!s.m_last_stats_update_ms && !s.session_stats()->video_decode_stats.network_dropped_frames);
        s.reconnectProfile(1080,0);
        s.set_suspended(true);
        brls::expire();
        assert(starts == 1 && s.m_restart_pending);
        s.set_suspended(false);
        s.restart();
        brls::drain();
        assert(starts == 2 && s.is_active());
        assert(s.profileHeight == 1080 && s.profileFps == 60);
        s.reconnectProfile(0,30);
        s.stop(false);
        brls::expire();
        assert(starts == 2 && !s.is_active());
    }
    {
        MoonlightSession old("host",1);
        old.connection_started();
        old.reconnectProfile(720,0);
    }
    MoonlightSession next("host",1);
    brls::expire();
    assert(starts == 2 && !next.is_active());
    next.connection_started();
    GameStreamClient::instance().displaySupport = false;
    next.reconnectProfile(720,0);
    assert(starts == 3 && !brls::pending);
    GameStreamClient::instance().displaySupport = true;
    GameStreamClient::instance().foundationCandidate = false;
    next.reconnectProfile(1080,0);
    assert(starts == 4 && !brls::pending);
    brls::drain();
    GameStreamClient::instance().foundationCandidate = true;
    for (auto unsupported : {Settings{1440, 100, 60}, Settings{-1, 200, 60}, Settings{720, 100, 120}}) {
        Settings::instance() = unsupported;
        assert(!next.canRestoreProfile());
        next.reconnectProfile(0,0);
        assert(next.hasProfileOverride() && !brls::pending);
    }
    Settings::instance() = {};
    assert(next.canRestoreProfile());
    next.reconnectProfile(0,0);
    assert(!next.hasProfileOverride() && !next.canRestoreProfile() && brls::pending);
    brls::expire();
    brls::drain();
    assert(starts == 5 && next.is_active() && !next.hasProfileOverride());
    next.reconnectProfile(0,0);
    assert(starts == 5 && !brls::pending);
    assert(!next.automaticFec());
    next.reconnectFec(false);
    offersFec = false;
    next.reconnectFec(true);
    assert(!next.automaticFec() && starts == 5);
    offersFec = true;
    next.reconnectFec(true);
    brls::drain();
    assert(next.automaticFec() && starts == 6 && !next.hasProfileOverride());
    next.reconnectProfile(720,30);
    brls::expire();
    brls::drain();
    assert(next.automaticFec() && starts == 7 && next.hasProfileOverride());
    next.reconnectFec(false);
    brls::drain();
    assert(!next.automaticFec() && starts == 8 && next.hasProfileOverride());
    next.stop(false);
    next.reconnectFec(true);
    assert(starts == 8);
    {
        MoonlightSession scaled("host", 2);
        scaled.setInitialProfile({-1, 75, 40, 6300, true});
        scaled.connection_started();
        int width, height;
        stream_size(width, height, -1, 75);
        assert(width == 960 && height == 540);
        scaled.m_config.width = width;
        scaled.m_config.height = height;
        auto screen = [&](int w, int h, uint64_t t) {
            Application::windowWidth = w;
            Application::windowHeight = h;
            fakeMs = t;
            scaled.follow_display_size();
        };
        screen(0, 0, 2000);
        screen(0, 0, 3100);
        assert(!brls::pending && scaled.is_active());
        screen(1920, 1080, 3200);
        screen(1280, 720, 3999);
        screen(1360, 768, 4020);
        screen(1920, 1080, 4100);
        screen(1920, 1080, 5099);
        assert(!brls::pending && scaled.is_active());
        screen(1920, 1080, 5100);
        assert(brls::pending && !scaled.is_active());
        brls::expire();
        brls::drain();
        stream_size(width, height, -1, 75);
        assert(width == 1440 && height == 810);
        scaled.m_config.width = width;
        scaled.m_config.height = height;
        screen(1920, 1080, 6100);
        scaled.reconnectProfile(720, 30);
        brls::expire();
        brls::drain();
        screen(1280, 720, 7100);
        screen(1280, 720, 9100);
        assert(!brls::pending && scaled.currentProfile().fps == 30);
        scaled.reconnectProfile(0, 0);
        brls::expire();
        brls::drain();
        assert(scaled.currentProfile().fps == 40 && scaled.currentProfile().height == -1);
        scaled.stop(false);
    }
    {
        Settings::instance() = {1440, 100, 60};
        MoonlightSession game("host", 3);
        game.setInitialProfile({720, 100, 60, 10100, true});
        game.connection_started();
        game.reconnectProfile(1080, 30);
        brls::expire();
        brls::drain();
        assert(game.currentProfile().height == 1080 && game.canRestoreProfile());
        game.reconnectProfile(0, 0);
        brls::expire();
        brls::drain();
        assert(game.currentProfile().height == 720 && game.currentProfile().fps == 60);
        assert(!game.canRestoreProfile() && Settings::instance().height == 1440);
        game.stop(false);
    }
    for (int error : {GS_TIMEOUT, GS_FAILED, GS_CANCELLED}) {
        MoonlightSession s("host", 1);
        s.connection_started();
        startError = error;
        s.reconnectFec(true);
        assert(!s.is_active() && !s.is_terminated() && s.reconnectError() == GS_OK);
        brls::drain();
        assert(s.is_terminated() && !s.is_active());
        assert(s.reconnectError() == (error == GS_CANCELLED ? GS_OK : error));
        s.stop(false);
    }
    {
        MoonlightSession s("host", 1);
        s.connection_started();
        startError = GS_TIMEOUT;
        s.reconnectProfile(720, 30);
        brls::expire();
        s.stop(false);
        brls::drain();
        assert(!s.is_active() && s.reconnectError() == GS_OK);
    }
    {
        MoonlightSession s("host", 1);
        s.connection_started();
        startError = GS_TIMEOUT;
        s.restart();
        startError = GS_OK;
        s.restart();
        brls::drain();
        assert(s.is_active() && !s.is_terminated() && s.reconnectError() == GS_OK);
        s.stop(false);
    }
    {
        MoonlightSession s("host", 1);
        s.connection_started();
        startError = GS_FAILED;
        s.restart();
        s.m_is_terminated = true;
        s.m_termination_error = ML_ERROR_NO_VIDEO_TRAFFIC;
        brls::drain();
        assert(s.reconnectError() == GS_OK && s.termination_error() == ML_ERROR_NO_VIDEO_TRAFFIC);
        s.stop(false);
    }
    recovery();
    stopDuringRecovery();
    rejectedDraws();
}
"""

def main():
    source = (ROOT / "app/src/streaming/MoonlightSession.cpp").read_text()
    header = stripped_header(ROOT / "app/src/streaming/MoonlightSession.hpp")
    support = FIXTURE.replace("struct GameStreamClient {", """struct GameStreamClient {
        bool foundationCandidate=true, displaySupport=true;
        GameStreamClient server_data(const std::string&) const {return *this;}
    """)
    support = support.replace("struct VideoDecodeStats {};",
                              "struct VideoDecodeStats {unsigned network_dropped_frames = 0;};")
    support = support.replace("struct IFFmpegVideoDecoder {", """struct IFFmpegVideoDecoder {
        bool outputSuspended = false;
        void set_output_suspended(bool value) { outputSuspended = value; }
        unsigned renderTicks = 0;
        void note_render_tick(uint64_t now) { assert(!outputSuspended); ++renderTicks; }
    """)
    support = support.replace("struct STREAM_CONFIGURATION {};",
                              "struct STREAM_CONFIGURATION { int width=0, height=0, fps=0, bitrate=0; };")
    support = support.replace("struct VideoRenderStats {};",
                              "struct VideoRenderStats { int rendered_fps = 0; };")
    support = support.replace("struct IVideoRenderer {", """bool drawOk = true;
    struct IVideoRenderer {
        bool submitFrame(NVGcontext*,int,int,AVFrame*,int) {
            stats.rendered_fps = 60; // last published sample can be stale
            ++draws;
            return drawOk;
        }
    """)
    queue_header = (ROOT / "app/src/streaming/AVFrameHolder.hpp").read_text()
    submit = method(queue_header, "enum class Presentation") + ";\n"
    submit += method(queue_header, "template<class Submit>")
    support = support.replace("struct AVFrameHolder {", """bool freshFrame = true, frameAvailable = true;
    struct AVFrameHolder {
        struct Queue {
            AVFrame frame;
            AVFrame* pop() {return frameAvailable ? &frame : nullptr;}
            bool confirmPresentation(AVFrame*) {return freshFrame;}
        } m_frame_queue;
    """ + submit)
    support = support.replace("struct GameStreamClient {", "bool allowQuit = false; struct GameStreamClient {")
    support = support.replace("void quit(const std::string&,F){}",
                              'void quit(const std::string&,F){assert(allowQuit);events.push_back("quit");}')
    client = (ROOT / "app/src/streaming/GameStreamClient.hpp").read_text()
    result = client[client.index("template <typename T> struct GSResult"):client.index("//struct Host;")]
    support = (support[:support.index("template<class T> struct GSResult")] +
               '#include "errors.h"\n' + result + support[support.index("struct IFFmpegVideoDecoder"):])
    support = support.replace("uint64_t LiGetMillis(){return 1000;}",
                              "uint64_t fakeMs=1000; uint64_t LiGetMillis(){return fakeMs;}")
    profiles = ROOT / "app/src/streaming/switch/GameProfiles.hpp"
    harness = support + stubs + f'\n#include "{profiles}"\n#define private public\n' + header + "\n#undef private\n"
    harness += source[source.index("int m_video_format;"):source.index("MoonlightSession* MoonlightSession::activeSession()")]
    harness += "\n".join(method(source, signature) for signature in (
        "void MoonlightSession::set_provider(",
        "MoonlightSession::MoonlightSession(",
        "MoonlightSession::~MoonlightSession()",
        "void MoonlightSession::connection_started()",
        "void MoonlightSession::requestRestart()",
        "void MoonlightSession::connection_terminated(",
        "void MoonlightSession::handle_connection_terminated(",
        "void MoonlightSession::connection_status_update(",
        "void MoonlightSession::stop(",
        "void MoonlightSession::recover()",
        "void MoonlightSession::restart()",
        "void MoonlightSession::draw(",
        "static void stream_size(",
        "void MoonlightSession::applyBitratePreset()",
        "void MoonlightSession::follow_display_size(",
        "bool MoonlightSession::canRestoreProfile()",
        "void MoonlightSession::reconnectProfile(",
        "void MoonlightSession::reconnectFec(",
        "void MoonlightSession::set_suspended(",
    ))
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "test"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:], "-pthread",
                        "-DPLATFORM_SWITCH", "-Iapp/src/streaming", "-Iapp/src/libgamestream",
                        "-x", "c++", "-", "-o", str(binary)],
                       input=harness + scenarios, text=True, check=True)
        subprocess.run([str(binary)], check=True)
    print("PASS profile")

if __name__ == "__main__":
    main()
