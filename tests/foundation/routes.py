#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the real Switch address selection against in-memory server replies."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method

stubs = r"""
#include <algorithm>
#include <atomic>
#include <cassert>
#include <functional>
#include <string>
#include <vector>
static std::function<void()> post;
namespace brls {
template<class F> void async(F worker) { worker(); }
template<class F> void sync(F reply) { assert(!post); post = reply; }
}
#include "GameStreamClient.hpp"
using namespace brls::literals;
GameStreamClient::GameStreamClient() = default;
using List = std::vector<std::string>;
static List attempts;
static std::string local = "192.0.2.5", remote = "home.test", other = "home.test:48989";
static std::string mac = "02:00:00:00:00:05";
static bool offline;
int gs_init(PSERVER_DATA server, const std::string address, const std::string& cert) {
    attempts.push_back(address);
    if (offline && address == local) return GS_IO_ERROR;
    if (!cert.empty() && address == other) return GS_CERT_MISMATCH;
    server->address = address;
    server->mac = address == other ? "00:00:00:00:00:00" : mac;
    server->pairedHttps = address != "unpaired.test";
    return GS_OK;
}
std::string gs_error() { return "mock error"; }
static void finish() {
    auto reply = std::move(post);
    post = {};
    if (reply) reply();
}
"""
scenarios = r"""
int main() {
    auto& client = GameStreamClient::instance();
    Host host;
    assert(Host::mac_key("0A-00-00-00-00-0B") == Host::mac_key("0a:00:00:00:00:0b"));
    assert(!Host::usable_mac("00:00:00:00:00:00"));
    host.address = local;
    host.remoteAddress = remote;
    host.extraAddresses = {other};
    host.mac = mac;
    int result;
    ServerCallback<SERVER_DATA> reply = [&](GSResult<SERVER_DATA> r) { result = r.code(); };
    auto connect = [&](const Host& h, List expected, int code = GS_OK) {
        attempts.clear();
        result = 999;
        client.connect(h, reply);
        finish();
        assert(attempts == expected && result == code);
    };
    connect(host, {local});
    assert(client.active_address(host) == local);
    auto manual = host;
    manual.sessionAddress = remote;
    connect(manual, {remote});
    assert(client.active_address(manual) == remote);
    assert(client.active_address(host) == local);
    assert(client.server_data(manual).address == remote);
    manual.sessionAddress = other;
    connect(manual, {other}, GS_WRONG_STATE);
    manual.sessionAddress = "not-saved.test";
    connect(manual, {}, GS_FAILED);
    offline = true;
    connect(host, {local, remote});
    assert(client.active_address(host) == remote);
    manual.sessionAddress = local;
    connect(manual, {local}, GS_IO_ERROR);
    connect(host, {remote});
    offline = false;
    client.check_route(host, "not-saved.test", reply);
    assert(result == GS_INVALID);
    client.check_route(host, local, reply);
    finish();
    assert(result == GS_OK && client.active_address(host) == remote);
    client.connect(manual, reply);
    client.forget_routes(host);
    finish();
    assert(result == GS_CANCELLED && client.server_data(manual).address.empty());
    client.connect(host, reply);
    client.forget_routes(host);
    finish();
    assert(result == GS_CANCELLED && client.active_address(host) == local);
    assert(client.server_data(host).address.empty());
    host.address = other;
    host.remoteAddress = "unpaired.test";
    host.serverCert = "certificate";
    host.extraAddresses = {local};
    connect(host, {other, "unpaired.test", local});
    client.forget_routes(host);
    host.extraAddresses.clear();
    connect(host, {other, "unpaired.test"}, GS_CERT_MISMATCH);
    host.serverCert.clear();
    connect(host, {other, "unpaired.test"}, GS_WRONG_STATE);
}
"""

source = (ROOT / "app/src/streaming/GameStreamClient.cpp").read_text()
body = stubs
for signature in ("void rebind_server_info(", "std::string host_key(",
                  "int connect_to_addresses_sync(", "void GameStreamClient::cache_server_data(",
                  "void GameStreamClient::connect_to_addresses(", "std::string GameStreamClient::active_address(",
                  "void GameStreamClient::connect(const Host&", "void GameStreamClient::check_route(",
                  "void GameStreamClient::remember_route(", "void GameStreamClient::forget_routes("):
    body += method(source, signature) + "\n"
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "routes"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:], "-DPLATFORM_SWITCH",
                    "-Itests/foundation/hosts", "-Iapp/src/streaming", "-Iapp/src/libgamestream",
                    "-Iapp/src/utils", "-Iapp/src/crypto", "-Iextern/moonlight-common-c/src",
                    "-x", "c++", "-", "app/src/utils/Host.cpp", "-l:libjansson.so.4", "-o", binary],
                   input=body + scenarios, cwd=ROOT, text=True, check=True)
    subprocess.run([binary], check=True)
print("PASS routes")
