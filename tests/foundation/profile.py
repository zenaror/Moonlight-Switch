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
#include "switch/StreamStart.hpp"
void LiInterruptConnection() { assert(false); }
struct Application { static inline int windowWidth = 1280, windowHeight = 720; };
struct Settings {
    static Settings& instance() { static Settings s; return s; }
    int height=540, scale=100, rate=60;
    int resolution() const { return height; }
    int native_resolution_scale() const { return scale; }
    int fps() const { return rate; }
};
constexpr int CONN_STATUS_POOR = 1;
namespace headset { void stop() {} }
void foundationMicRequest(bool) {}
bool offersFec = true;
bool foundationFecActive() { return offersFec; }
namespace brls {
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
int main() {
    MoonlightSessionDecoderAndRenderProvider provider;
    MoonlightSession::set_provider(&provider);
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
    support = support.replace("struct STREAM_CONFIGURATION {};",
                              "struct STREAM_CONFIGURATION { int width=0, height=0; };")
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
        "void MoonlightSession::connection_status_update(",
        "void MoonlightSession::stop(",
        "void MoonlightSession::restart()",
        "static void stream_size(",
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
