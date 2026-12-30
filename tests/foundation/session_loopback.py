#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Send the Switch GameStream session requests to an isolated local HTTPS fixture."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
from urllib.parse import urlsplit

from https_loopback import Handler, Host, LOOPBACK, SRC, identity

sys.path.insert(0, str(SRC.parents[1] / "scripts"))
from test_stream_lifecycle import method


class Sessions(Handler):
    def do_GET(self):
        path = urlsplit(self.path).path
        self.server.requests.append(path)
        attempt = self.server.requests.count(path)
        tag = {"/launch": "gamesession", "/resume": "resume", "/cancel": "cancel"}[path]
        if attempt == 1:
            return self.answer(200, b"")
        if attempt == 2:
            return self.answer(200, b'<root status_code="200"><appInstance>A</appInstance></root>')
        if attempt == 3:
            return self.answer(200, b'<root status_code="200"><' + tag.encode() + b'>0')
        assert attempt == 4
        self.answer(200, f'<root status_code="200"><{tag}>1</{tag}></root>'.encode())


STUBS = r"""
#include "client.h"
#include "errors.h"
#include "http.h"
#include "SessionReply.hpp"
#include <cassert>
#include <cstring>
#include <string>
void http_cleanup();
struct CryptoManager { static Data random_bytes(size_t n) { return Data(n); } };
const char* LiGetLaunchUrlQueryParameters() { return ""; }
bool foundation::supportsBitrate(const Endpoint&, AbrCapabilities&) { return false; }
"""

CHECK = r"""
int main(int argc, char** argv) {
    assert(argc == 2 && http_init(".") == GS_OK);
    SERVER_DATA pc{};
    pc.address = "127.0.0.1";
    pc.serverInfo.address = pc.address.c_str();
    pc.pinnedKey = "server.pub";
    pc.httpsPort = std::stoi(argv[1]);
    pc.paired = pc.foundationCandidate = true;
    STREAM_CONFIGURATION cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.fps = 60;
    cfg.audioConfiguration = AUDIO_CONFIGURATION_STEREO;
    for (int phase = 0; phase < 3; ++phase) {
        for (int i = 1; i <= 4; ++i) {
            const int result = phase == 2 ? gs_quit_app(&pc)
                : gs_start_app(&pc, &cfg, phase == 0 ? 7 : 99, false, false, 1);
            assert((result == GS_OK) == (i == 4));
            assert(pc.currentGame == (phase || i == 4 ? 7 : 0));
        }
    }
    http_cleanup();
}
"""


def build(work):
    logger = work / "borealis/core/logger.hpp"
    logger.parent.mkdir(parents=True)
    logger.write_text("""#pragma once
namespace brls { struct Logger {
    static void error(const char*, ...) {}
    static void info(const char*, ...) {}
    static void warning(const char*, ...) {}
}; }
""")
    (work / "borealis.hpp").write_text('#include "borealis/core/logger.hpp"\n')
    src = (SRC / "libgamestream/client.cpp").read_text()
    code = STUBS + src[src.index("#define CHANNEL_COUNT_STEREO"):src.index("int extractVersionQuad")]
    code += src[src.index("static thread_local std::string _gs_error"):src.index("int gs_unpair(")]
    code += method(src, "int gs_start_app(") + method(src, "int gs_quit_app(") + CHECK
    flags = ["-std=c++17", "-DPLATFORM_SWITCH", "-DUSE_OPENSSL_CRYPTO", "-I.",
             "-I" + str(SRC.parents[1] / "extern/moonlight-common-c/src")]
    flags.extend("-I" + str(SRC / name) for name in ("crypto", "libgamestream", "foundation"))
    if os.environ.get("SANITIZE") == "1":
        flags.extend(["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"])
    subprocess.run([os.environ.get("CXX", "g++"), *flags, "-x", "c++", "-", SRC / "crypto/Data.cpp",
                    SRC / "libgamestream/http.cpp", SRC / "libgamestream/xml.cpp", "-o", "test",
                    "-lcurl", "-lexpat"], cwd=work, input=code, text=True, check=True)


def main():
    if not __debug__:
        raise SystemExit("Run with Python assertions enabled")
    with tempfile.TemporaryDirectory() as tmp, Host((LOOPBACK, 0), Sessions) as host:
        work = Path(tmp)
        build(work)
        context = identity(work)
        (work / "client.key").rename(work / "key.pem")
        host.socket = context.wrap_socket(host.socket, server_side=True)
        host.requests, host.errors = [], []
        thread = threading.Thread(target=host.serve_forever, daemon=True)
        thread.start()
        try:
            result = subprocess.run(["./test", str(host.server_port)], cwd=work, timeout=30,
                                    env=dict(os.environ, NO_PROXY="*", no_proxy="*"), stderr=subprocess.PIPE)
            if result.returncode:
                for line in result.stderr.decode(errors="replace").splitlines():
                    if "Assertion " in line or "runtime error:" in line or "Sanitizer:" in line:
                        print(line, file=sys.stderr)
                result.check_returncode()
        finally:
            host.shutdown()
            thread.join()
        assert not host.errors, host.errors
        assert host.requests == [path for path in ("/launch", "/resume", "/cancel") for _ in range(4)]
    print("PASS GameStream HTTPS session replies and request order")


if __name__ == "__main__":
    main()
