"""Exercise GameStream launch, resume and quit with in-memory replies."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method


STUBS = r"""
#include "client.h"
#include "errors.h"
#include "http.h"
#include "Bitrate.hpp"
#include "SessionReply.hpp"
#include <cassert>
#include <cstring>
#include <cstdio>
// Isolate existing diagnostics in the upstream file helpers.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-result"
#include "Data.cpp"
#pragma GCC diagnostic pop
std::string info, response, request;
bool bitrate = false;
int readStatus = GS_OK;
int probes = 0, requests = 0;
bool foundation::supportsBitrate(const Endpoint& endpoint, AbrCapabilities& caps) {
    ++probes;
    if (bitrate) caps = {true, 30000};
    assert(endpoint.baseUrl == "https://host.test:47984" && endpoint.pin == "test-pin");
    return bitrate;
}
int http_request(const std::string& url, Data* out, HTTPRequestTimeout,
                 const std::atomic_bool*, const std::string& pin) {
    assert(pin == "test-pin");
    ++requests;
    request = url;
    if (readStatus != GS_OK) return readStatus;
    auto& reply = url.find("/serverinfo?") != std::string::npos ? info : response;
    *out = Data(reply.data(), reply.size());
    return GS_OK;
}
struct CryptoManager {
    static Data random_bytes(size_t size) {
        static unsigned char counter = 0;
        Data value(size);
        value.bytes()[0] = ++counter;
        return value;
    }
};
const char* LiGetLaunchUrlQueryParameters() { return "&existing=1"; }
std::string lastError;
void gs_set_error(std::string error) { lastError = error; }
"""

SCENARIOS = r"""
int main() {
    SERVER_DATA server{};
    server.address = "host.test";
    server.serverInfo.address = server.address.c_str();
    server.pinnedKey = "test-pin";
    server.httpsPort = 47984;
    for (int status : {GS_TIMEOUT, GS_CERT_MISMATCH, GS_FAILED}) {
        readStatus = status;
        for (bool tls : {true, false}) {
            assert(load_serverinfo(&server, tls) ==
                   (status == GS_FAILED ? GS_IO_ERROR : status));
            assert(request.find("/serverinfo?") != std::string::npos);
        }
        PAPP_LIST list = nullptr;
        assert(gs_applist(&server, &list) == (status == GS_TIMEOUT ? GS_TIMEOUT : GS_IO_ERROR));
        assert(!list && request.find("/applist?") != std::string::npos);
    }
    readStatus = GS_OK;
    STREAM_CONFIGURATION config{};
    config.width = 1280;
    config.height = 720;
    config.fps = 60;
    config.audioConfiguration = AUDIO_CONFIGURATION_STEREO;
    auto discover = [&](const std::string& features, bool tls = true, bool paired = true) {
        info = "<root status_code=\"200\"><currentgame>0</currentgame><PairStatus>" +
            std::string(paired ? "1" : "0") + "</PairStatus><appversion>7.1.431.-1</appversion>"
            "<state>SUNSHINE_SERVER_FREE</state><ServerCodecModeSupport>3</ServerCodecModeSupport>" +
            features + "</root>";
        assert(load_serverinfo(&server, tls) == GS_OK);
    };
    auto run = [&](const std::string& answer) {
        response = "<root status_code=\"200\">" + answer + "</root>";
        return gs_start_app(&server, &config, 7, false, false, 1);
    };
    const std::string launch = "<gamesession>1</gamesession><sessionUrl0>rtsp://host.test:48010</sessionUrl0>";
    const std::string resume = "<resume>1</resume><sessionUrl0>rtsp://host.test:48100</sessionUrl0>";
    const std::string features = "<SunshineVersion>Foundation</SunshineVersion>"
                                 "<VddCapabilityVersion>1</VddCapabilityVersion>";
    discover(features + "<uniqueid>desktop</uniqueid>");
    assert(server.profileId == "desktop" && !server.probeAvailable);
    using Software = SERVER_DATA::Software;
    assert(server.pairedHttps && server.software == Software::Foundation);
    server.probeAvailable = true;
    discover(features, false);
    assert(server.profileId.empty() && !server.probeAvailable);
    assert(!server.foundationCandidate && !server.displaySupport);
    discover(features, true, false);
    assert(!server.foundationCandidate && !server.displaySupport);
    assert(!server.pairedHttps);
    discover("<hostname>PS5</hostname>");
    assert(server.software == Software::Sunshine && !server.foundationCandidate);
    discover("<hostname>Foundation</hostname><SunshineVersion>ProsperoSunshine</SunshineVersion>"
             "<AiCapability>1</AiCapability>");
    assert(server.software == Software::Prospero && !server.foundationCandidate);
    discover("<SunshineVersion>Other</SunshineVersion><AiCapability>0</AiCapability>");
    assert(server.software == Software::Compatible && server.foundationCandidate);
    discover("<SunshineVersion>v1</SunshineVersion>");
    assert(!server.foundationCandidate && !server.displaySupport);
    assert(server.profileId.empty() && !server.probeAvailable);
    assert(run(launch) == GS_OK && server.currentGame == 7);
    assert(request.find("/launch?") != std::string::npos);
    assert(request.find("&mode=1280x720x60") != std::string::npos);
    auto copy = server;
    for (int i = 0; i < 64; ++i) {
        assert(run(resume) == GS_OK && probes == 0);
        assert(request.find("/resume?") != std::string::npos);
        assert(request.substr(request.size() - 11) == "&existing=1");
        assert(request.find("&mode=") == std::string::npos && server.bitrateClient.empty());
        assert(!strcmp(server.serverInfo.rtspSessionUrl, "rtsp://host.test:48100"));
        assert(!strcmp(copy.serverInfo.rtspSessionUrl, "rtsp://host.test:48010"));
    }
    assert(run("<resume>1</resume>") == GS_OK && !server.serverInfo.rtspSessionUrl);
    assert(!strcmp(copy.serverInfo.rtspSessionUrl, "rtsp://host.test:48010"));
    discover(features);
    assert(server.foundationCandidate && server.displaySupport);
    assert(server.profileId == server.pinnedKey);
    server.displayQuery = "&useVdd=1";
    assert(run(launch) == GS_OK && probes == 1 && server.bitrateClient.empty());
    assert(request.find("&useVdd=1") != std::string::npos);
    assert(run(resume) == GS_OK && probes == 2 && server.bitrateClient.empty());
    assert(request.find("&mode=1280x720x60") != std::string::npos);
    bitrate = true;
    for (int i = 0; i < 64; ++i) {
        auto previous = server.bitrateClient;
        assert(run(resume) == GS_OK);
        assert(!server.bitrateClient.empty() && server.bitrateClient != previous);
        assert(server.abrCapabilities.feedback && server.abrCapabilities.hostLimit == 30000);
        assert(request.find("&clientname=" + server.bitrateClient) != std::string::npos);
    }
    // A rejection must not pick a session name or change the next request
    // from launch to resume. Older hosts use gamesession for both paths.
    discover(features);
    assert(run("<gamesession>0</gamesession>") == GS_FAILED);
    assert(!server.currentGame && server.bitrateClient.empty());
    response = "<root status_code=\"403\" status_message=\"denied\"/>";
    assert(gs_start_app(&server, &config, 7, false, false, 1) == GS_ERROR);
    assert(!server.currentGame && server.bitrateClient.empty());
    assert(run(launch) == GS_OK && request.find("/launch?") != std::string::npos);
    assert(run("<resume>0</resume>") == GS_FAILED && server.bitrateClient.empty());
    assert(run(launch) == GS_OK && request.find("/resume?") != std::string::npos);
    assert(run("<resume>0</resume><gamesession>1</gamesession>") == GS_FAILED);
    // A 200 status alone doesn't confirm an action. Keep the last working
    // URL and the host's game ID until an unambiguous response arrives.
    for (const std::string tag : {"gamesession", "resume", "cancel"}) {
        const bool quit = tag == "cancel";
        const int game = tag == "gamesession" ? 0 : 15;
        server.currentGame = game;
        const auto previousUrl = server.sessionUrl;
        const auto previousClient = server.bitrateClient;
        assert(previousUrl);
        auto submit = [&](const std::string& answer) {
            const int before = requests;
            response = "<root status_code=\"200\">" + answer + "</root>";
            const int result = quit ? gs_quit_app(&server) : gs_start_app(&server, &config, 7, false, false, 1);
            assert(requests == before + 1);
            assert(request.find(quit ? "/cancel?" : game ? "/resume?" : "/launch?") != std::string::npos);
            return result;
        };
        auto flag = [&](const std::string& value) { return "<" + tag + ">" + value + "</" + tag + ">"; };
        for (const auto& invalid : {std::string{}, flag(""), flag("\t0 \n"), flag("?"), flag("2"),
                 flag("11"), flag("1") + flag(""), flag("<value>1</value>"),
                 "<info>" + flag("1") + "</info>", flag("0") + flag("1")}) {
            lastError.clear();
            assert(submit(invalid + "<sessionUrl0>rtsp://other.test</sessionUrl0>") == GS_FAILED);
            assert(!lastError.empty() && server.currentGame == game);
            assert(server.sessionUrl == previousUrl && server.serverInfo.rtspSessionUrl == previousUrl->c_str());
            assert(quit ? server.bitrateClient == previousClient : server.bitrateClient.empty());
        }
        assert(submit(quit ? "<resume>1</resume>" : "<cancel>1</cancel>") == GS_FAILED);
        if (tag == "resume") {
            assert(submit(flag("") + "<gamesession>1</gamesession>") == GS_FAILED);
            assert(submit(flag("1") + "<gamesession>0</gamesession>") == GS_FAILED);
        }
        assert(submit("<appInstance>A</appInstance>" + flag("\r\n 1\t") +
                      "<sessionUrl0>rtsp://host.test:48010</sessionUrl0>") == GS_OK);
        assert(server.currentGame == (game ? game : 7));
        if (quit) {
            assert(server.bitrateClient == previousClient && server.sessionUrl == previousUrl);
        } else {
            assert(!server.bitrateClient.empty());
            assert(!strcmp(server.serverInfo.rtspSessionUrl, "rtsp://host.test:48010"));
        }
    }
    // A shortcut for app 7 cannot replace the currently running app 15.
    assert(run(launch) == GS_OK && server.currentGame == 15);
    assert(request.find("/resume?") != std::string::npos && request.find("appid=") == std::string::npos);
    assert(run(resume) == GS_OK && server.currentGame == 15);
    for (const std::string bad : {"<root status_code=\"403\"><cancel>1</cancel></root>",
                                  "<root status_code=\"200\"><cancel>1</cancel>"}) {
        response = bad;
        assert(gs_quit_app(&server) != GS_OK && server.currentGame == 15);
    }
    readStatus = GS_TIMEOUT;
    assert(gs_quit_app(&server) == GS_TIMEOUT && server.currentGame == 15);
    readStatus = GS_OK;
    // A partial /serverinfo must fail discovery instead of throwing in
    // the XML reader or passing a zero codec mask to common-c.
    const std::string mask = "<ServerCodecModeSupport>3</ServerCodecModeSupport>";
    for (const char* value : {"", "0", "3oops", "2147483648", "-2147483649"}) {
        discover(features);
        info.replace(info.find(mask), mask.size(), *value ?
            "<ServerCodecModeSupport>" + std::string(value) + "</ServerCodecModeSupport>" : "");
        assert(load_serverinfo(&server, true) == GS_INVALID);
    }
}
"""


def main():
    src = ROOT / "app/src"
    client = (src / "libgamestream/client.cpp").read_text()
    harness = STUBS + client[client.index("#define CHANNEL_COUNT_STEREO"):client.index("int extractVersionQuad")]
    harness += method(client, "static int load_serverinfo(")
    harness += method(client, "int gs_applist(")
    harness += method(client, "int gs_start_app(")
    harness += method(client, "int gs_quit_app(")
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "test"
        (Path(tmp) / "borealis.hpp").write_text(
            "namespace brls { struct Logger { static void error(const char*, ...) {} }; }\n")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:],
                        "-DPLATFORM_SWITCH", "-I" + tmp, "-I" + str(src / "libgamestream"),
                        "-I" + str(src / "foundation"), "-I" + str(src / "crypto"),
                        "-I" + str(ROOT / "extern/moonlight-common-c/src"),
                        "-x", "c++", "-", src / "libgamestream/xml.cpp",
                        "-lexpat", "-o", binary], input=harness + SCENARIOS, text=True, check=True)
        subprocess.run([binary], check=True)
    print("PASS launch")


if __name__ == "__main__":
    main()
