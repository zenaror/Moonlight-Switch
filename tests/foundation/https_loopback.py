#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise FoundationHttp with an in-process HTTPS host and disposable mutual TLS."""
import http.server
import json
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading
import time
from urllib.parse import parse_qs, urlsplit

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "app/src"
SIZE = 512 * 1024
LOOPBACK = "127.0.0.1"


class Host(http.server.ThreadingHTTPServer):
    def handle_error(self, request, address):
        # Several tests intentionally interrupt the transfer.
        if not isinstance(sys.exc_info()[1], (ConnectionResetError, BrokenPipeError, ssl.SSLEOFError)):
            self.errors.append(str(sys.exc_info()[1]))
            super().handle_error(request, address)


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def answer(self, status, body, **headers):
        if isinstance(body, dict):
            body = json.dumps(body).encode()
            headers["Content-Type"] = "application/json"
        self.send_response(status)
        self.send_header("Content-Length", str(len(body)))
        for name, value in headers.items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def download(self, query):
        host = self.server
        assert host.samples[-4:] == [self.client_address[1]] * 4
        assert query["bytes"] == [str(SIZE)]
        nonce, = query["nonce"]
        assert len(nonce) == 32 and nonce not in host.seen
        host.seen.add(nonce)
        case = len(host.seen)
        headers = {"X-Bandwidth-Probe-Nonce": nonce, "X-Bandwidth-Probe-Version": "1",
                   "Content-Type": "application/octet-stream"}
        if case == 2:
            return self.answer(429, {"error": "rate_limited"})
        if case == 3:
            return self.answer(409, {"error": "stream_active"})
        if case == 4:
            headers["X-Bandwidth-Probe-Nonce"] = "stale"
        if case == 5:
            headers["X-Bandwidth-Probe-Version"] = "2"
        if case == 6:
            return self.answer(200, b"x", **headers)
        if case == 7:
            return self.answer(302, b"", Location="/unexpected")
        if case == 8:
            return self.answer(200, b"x" * (SIZE + 1), **headers)
        if case == 9:
            self.send_response(200)
            self.send_header("Content-Length", str(SIZE))
            for name, value in headers.items():
                self.send_header(name, value)
            self.end_headers()
            for i in range(256):
                self.wfile.write(b"x" * (SIZE // 256))
                if not i:
                    (host.work / "sending").touch()
                time.sleep(.025)
            return
        assert case in (1, 4, 5)
        self.answer(200, b"x" * SIZE, **headers)

    def do_GET(self):
        assert self.connection.getpeercert()
        assert int(self.headers.get("Content-Length", "0")) == 0
        url = urlsplit(self.path)
        port = self.client_address[1]
        host = self.server
        if url.path == "/api/network/capabilities":
            host.samples.append(port)
            probe = dict(version=1, endpoint="/api/network/probe", minBytes=65536, maxBytes=4 * 1024 * 1024)
            return self.answer(200, dict(version=1, features=["bandwidth-probe-v1"], bandwidthProbe=probe))
        if url.path == "/api/network/probe":
            return self.download(parse_qs(url.query))
        if url.path == "/api/abr/capabilities":
            return self.answer(200, dict(supported=True, version=1, llmEnabled=False, hostMaxBitrate=13000))
        if url.path == "/bitrate":
            if not url.query:
                return self.answer(200, b'<root status_code="400" status_message="Missing bitrate parameter">'
                                        b'<bitrate>0</bitrate></root>')
            query = parse_qs(url.query)
            kbps, = query["bitrate"]
            assert kbps in ("6300", "6600") and query["clientname"] == ["test-client"]
            host.actions.append((port, kbps))
            status = 503 if host.feedback == 5 and kbps == "6300" else 200
            return self.answer(status, f'<root status_code="200" clientname="test-client" bitrate="{kbps}">'
                               '<bitrate>1</bitrate></root>'.encode())
        raise AssertionError(self.path)

    def do_POST(self):
        assert self.connection.getpeercert() and self.headers["Content-Type"] == "application/json"
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        host = self.server
        port = self.client_address[1]
        if self.path == "/api/abr":
            host.actions.append((port, "enable" if body["enabled"] else "disable"))
            return self.answer(200, dict(success=True, bitrateApplied=True, **body))
        assert self.path == "/api/abr/feedback"
        assert body["packetLoss"] == 0 and body["decodeFps"] == 60
        assert body["droppedFrames"] == 0 and body["rttMs"] == 2
        host.actions.append((port, "feedback"))
        host.feedback += 1
        if host.feedback == 3:
            return self.answer(400, dict(error="No active streaming session for this client"))
        if host.feedback in (4, 5):
            return self.answer(503 if host.feedback == 4 else 400, dict(error="ABR not enabled for this client"))
        self.answer(200, dict(bitrateApplied=True, newBitrate=body["currentBitrate"] * 105 // 100))


def identity(work):
    def openssl(*args):
        subprocess.run(["openssl", *args], check=True, cwd=work, capture_output=True)

    openssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1", "-subj", "/CN=Loopback",
            "-keyout", "ca.key", "-out", "ca.pem")
    (work / "alt.cnf").write_text(f"subjectAltName=IP:{LOOPBACK}\n")
    for who in ("server", "client"):
        openssl("req", "-new", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=" + who,
                "-keyout", who + ".key", "-out", who + ".csr")
        openssl("x509", "-req", "-in", who + ".csr", "-days", "1", "-CA", "ca.pem",
                "-CAkey", "ca.key", "-CAcreateserial", "-out", who + ".pem", "-extfile", "alt.cnf")
        openssl("x509", "-in", who + ".pem", "-noout", "-pubkey", "-out", who + ".pub")
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(work / "server.pem", work / "server.key")
    context.load_verify_locations(cafile=work / "ca.pem")
    context.verify_mode = ssl.CERT_REQUIRED
    return context


def build(work):
    (work / "borealis.hpp").write_text("namespace brls { struct Logger { static void error(const char*, ...) {} }; }\n")
    flags = ["-std=c++17", "-pthread", "-DPLATFORM_SWITCH", "-DUSE_OPENSSL_CRYPTO", "-I."]
    flags.extend("-I" + str(SRC / name) for name in ("libgamestream", "crypto", "foundation"))
    if os.environ.get("SANITIZE") == "1":
        flags.extend(["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                      "-fno-omit-frame-pointer"])
    files = [HERE / "https_loopback.cpp", SRC / "crypto/Data.cpp", SRC / "libgamestream/FoundationHttp.cpp"]
    files.extend(SRC / "foundation" / (s + ".cpp") for s in ("Abr", "Bitrate", "Displays", "Commands", "NetworkProbe"))
    subprocess.run([os.environ.get("CXX", "g++"), *flags, *files, "-o", "test",
                    "-lcurl", "-lcrypto", "-l:libjansson.so.4", "-lexpat"], cwd=work, check=True)


def main():
    if not __debug__:
        raise SystemExit("Run with Python assertions enabled")
    with tempfile.TemporaryDirectory() as tmp, Host((LOOPBACK, 0), Handler) as host:
        host.work = Path(tmp)
        build(host.work)
        context = identity(host.work)
        host.socket = context.wrap_socket(host.socket, server_side=True)
        host.actions, host.samples, host.errors, host.seen, host.feedback = [], [], [], set(), 0
        thread = threading.Thread(target=host.serve_forever, daemon=True)
        thread.start()
        try:
            subprocess.run(["./test", f"https://{LOOPBACK}:{host.server_port}"],
                           cwd=host.work, check=True, timeout=30)
        finally:
            host.shutdown()
            thread.join()
        assert not host.errors, host.errors
        assert len(host.seen) == 9 and len(host.samples) == 37
        assert len({port for port, _ in host.actions}) == 1
        assert [action for _, action in host.actions] == [
            "enable", "feedback", "6300", "enable", "feedback", "disable", "6300",
            "enable", "feedback", "feedback", "feedback", "6600", "6300"
        ], host.actions
    print("PASS paired HTTPS, probe cancellation, ABR handoff and connection reuse")


if __name__ == "__main__":
    main()
