// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/foundation/Abr.hpp"
#include <cassert>

using namespace foundation;

struct Host final : AbrChannel {
    int changes = 0, value = 0;
    long feedbackStatus = 200;
    std::string config, sample, ack, action;
    bool setTarget(int kbps) override {
        ++changes;
        value = kbps;
        return kbps != 7500;
    }
    std::string configure(const std::string& body) override {
        config = body;
        return ack;
    }
    HttpReply feedback(const std::string& body) override {
        sample = body;
        return {feedbackStatus, action};
    }
};

int main() {
    auto caps = parseAbrCapabilities(R"({"supported":true,"llmEnabled":false,"version":1,"hostMaxBitrate":13000})");
    assert(caps.feedback && caps.hostLimit == 13000);
    assert(!parseAbrCapabilities("{}").feedback);
    assert(!parseAbrCapabilities(R"({"supported":true,"version":1})").feedback);
    assert(!parseAbrCapabilities(R"({"supported":true,"version":1,"llmEnabled":true})").feedback);
    assert(!parseAbrCapabilities(R"({"supported":true,"version":2,"llmEnabled":false})").feedback);
    assert(!parseAbrCapabilities(R"({"supported":true,"version":1,"version":1,"llmEnabled":false})").feedback);
    assert(!parseAbrCapabilities(R"({"supported":true,"version":1,"llmEnabled":false,"hostMaxBitrate":-2})").feedback);
    Host host;
    AbrState state(10000, 100000, caps);
    host.ack = R"({"success":true,"enabled":true,"mode":"balanced","minBitrate":3000,"maxBitrate":13000,"bitrateApplied":true})";
    assert(state.select(host, AbrMode::Balanced, 10000));
    assert(state.remote && state.base == 10000 && host.changes == 0);
    assert(host.config == R"({"enabled":true,"mode":"balanced","minBitrate":3000,"maxBitrate":13000})");
    Window ok{60,0,60,60,8,false}, loss{54,6,54,54,8,false};
    host.action = R"({"newBitrate":10500,"bitrateApplied":true})";
    assert(state.update(host, ok, 8, 0));
    assert(host.changes == 0 && state.target == 10500 && state.base == 10000);
    assert(host.sample.find("\"rttMs\":8") != std::string::npos);
    host.action = R"({"bitrateApplied":true})";
    assert(state.update(host, loss, 20, 0) && state.target == 10500);
    assert(host.sample.find("\"packetLoss\":10.") != std::string::npos);
    auto reset = state;
    Host restarted;
    restarted.action = R"({"bitrateApplied":true,"reason":"ABR not enabled"})";
    assert(reset.update(restarted, ok, 1, 0) && !reset.remote && !reset.supported);
    assert(reset.mode == AbrMode::Balanced && restarted.changes == 0);
    assert(reset.update(restarted, ok, 1, 10000) && restarted.changes == 1);
    // A v1 host can also reject feedback before invoking its controller.
    Host disabled;
    disabled.action = R"({"error":"ABR not enabled for this client"})";
    for (long status : {0, 200, 403, 500}) {
        disabled.feedbackStatus = status;
        assert(!state.update(disabled, ok, 1, 0));
    }
    disabled.feedbackStatus = 400;
    for (auto body : {R"({"error":"No active streaming session for this client"})",
                      R"({"error":"ABR not enabled for this client","newBitrate":9000})",
                      R"({"error":"Invalid JSON body"})", R"({"bitrateApplied":true})", ""}) {
        disabled.action = body;
        assert(!state.update(disabled, ok, 1, 0));
    }
    assert(state.remote && state.supported && state.target == 10500);
    auto fallback = state;
    disabled.action = R"({"error":"ABR not enabled for this client"})";
    assert(fallback.update(disabled, ok, 1, 0));
    assert(!fallback.remote && !fallback.supported && fallback.mode == AbrMode::Balanced);
    assert(fallback.target == 10500 && fallback.base == 10000 && disabled.changes == 0);
    assert(fallback.update(disabled, loss, 20, 7350) && disabled.changes == 1);
    for (auto bad : {"{}", R"({"bitrateApplied":false})", R"({"bitrateApplied":true,"newBitrate":13001})",
                     R"({"bitrateApplied":true,"newBitrate":10})", R"({"bitrateApplied":true,"newBitrate":"8000"})"}) {
        host.action = bad;
        assert(!state.update(host, ok, 20, 0) && state.target == 10500);
    }
    // A manual change updates both the starting rate and range while ABR stays on.
    host.ack = R"({"success":true,"enabled":true,"mode":"balanced","minBitrate":3000,"maxBitrate":12000})";
    assert(state.select(host, state.mode, 6000));
    assert(state.remote && state.base == 6000 && state.target == 6000);
    assert(host.changes == 1 && host.value == 6000 && state.range().maximum == 12000);
    assert(!state.select(host, state.mode, 7500) && state.base == 6000);
    assert(!state.select(host, state.mode, 15000) && state.base == 6000);
    assert(state.update(host, ok, 0, 6200));
    assert(!state.select(host, AbrMode::Off, 6000) && state.remote);
    host.ack = R"({"success":true,"enabled":false})";
    assert(state.select(host, AbrMode::Off, state.base));
    assert(!state.remote && host.value == 6000 && state.target == 6000);
    assert(host.config == R"({"enabled":false})");
    assert(!state.update(host, ok, 8, 0));

    for (bool remote : {false, true}) {
        Host partial;
        partial.ack = R"({"success":true,"enabled":true,"mode":"balanced","minBitrate":3000,"maxBitrate":15000})";
        AbrState stopping(7500, 100000, {remote, 0});
        assert(stopping.select(partial, AbrMode::Balanced, 7500) && stopping.remote == remote);
        assert(stopping.update(partial, ok, 0, 9000));
        partial.ack = R"({"success":true,"enabled":false})";
        assert(!stopping.select(partial, AbrMode::Off, stopping.base));
        assert(!stopping.remote && stopping.mode == AbrMode::Off);
        assert(stopping.target == 9000 && stopping.base == 9000);
        assert(!stopping.update(partial, ok, 0, 9500) && partial.changes == 2);
        assert(stopping.select(partial, AbrMode::Off, 6000) && stopping.target == 6000);
    }

    Host legacy;
    AbrState local(10000, 100000, {});
    assert(local.select(legacy, AbrMode::Quality, 10000) && !local.remote);
    assert(local.update(legacy, ok, 8, 10500) && legacy.value == 10500);
    assert(!local.update(legacy, ok, 8, 15001));
    assert(legacy.config.empty() && legacy.sample.empty());
    assert(state.select(host, AbrMode::LowLatency, 6000) && !state.remote);
    assert(state.range().maximum == 7200);
    host.cancelled = true;
    assert(!state.update(host, ok, 0, 6100));
    assert(!state.select(host, AbrMode::Off, 6000));
}
