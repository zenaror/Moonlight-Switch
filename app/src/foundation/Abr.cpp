// SPDX-License-Identifier: GPL-3.0-or-later
#include "Abr.hpp"
#include <cstring>
#include <jansson.h>

namespace foundation {
namespace {
using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
Json object(const std::string& body) {
    Json root(body.size() > 32768 ? nullptr :
        json_loadb(body.data(), body.size(), JSON_REJECT_DUPLICATES, nullptr), json_decref);
    if (!json_is_object(root.get())) root.reset();
    return root;
}

bool acknowledged(const Json& reply, bool enabled) {
    if (!reply || !json_is_true(json_object_get(reply.get(), "success"))) return false;
    auto* active = json_object_get(reply.get(), "enabled");
    return enabled ? json_is_true(active) : json_is_false(active);
}

bool configure(AbrChannel& channel, AbrState& state) {
    auto range = state.range();
    const auto* name = abrName(state.mode);
    const auto text = std::string("{\"enabled\":true,\"mode\":\"") + name +
        "\",\"minBitrate\":" + std::to_string(range.minimum) +
        ",\"maxBitrate\":" + std::to_string(range.maximum) + "}";
    auto reply = object(channel.configure(text));
    if (!acknowledged(reply, true)) return false;
    auto* actual = json_string_value(json_object_get(reply.get(), "mode"));
    auto* applied = json_object_get(reply.get(), "bitrateApplied");
    auto low = json_integer_value(json_object_get(reply.get(), "minBitrate"));
    auto high = json_integer_value(json_object_get(reply.get(), "maxBitrate"));
    if (!actual || std::strcmp(name, actual) || (applied && !json_is_true(applied)) ||
        high < 500 || high > range.maximum || low != std::min<json_int_t>(high, range.minimum))
        return false;
    if (high < range.maximum) {
        state.limit = int(high);
        state.base = std::min(state.base, state.limit);
        state.target = std::min(state.target, state.limit);
    }
    return true;
}
}

AbrCapabilities parseAbrCapabilities(const std::string& body) {
    auto reply = object(body);
    if (!reply || !json_is_true(json_object_get(reply.get(), "supported")) ||
        json_integer_value(json_object_get(reply.get(), "version")) != 1) return {};
    auto* limit = json_object_get(reply.get(), "hostMaxBitrate");
    const auto kbps = json_integer_value(limit);
    if ((limit && !json_is_integer(limit)) || kbps < 0 || kbps > 800000) return {};
    // A host can forward app titles and statistics to an AI service. Keep
    // decisions local unless it explicitly reports that feature disabled.
    return {bool(json_is_false(json_object_get(reply.get(), "llmEnabled"))), int(kbps)};
}

const char* abrName(AbrMode mode) {
    switch (mode) {
        case AbrMode::Balanced: return "balanced";
        case AbrMode::Quality: return "quality";
        case AbrMode::LowLatency: return "lowLatency";
        case AbrMode::Off: return "off";
    }
    return "off";
}

AbrState::AbrState(int initial, int deviceLimit, AbrCapabilities capabilities) {
    limit = capabilities.hostLimit ? std::min(deviceLimit, capabilities.hostLimit) : deviceLimit;
    base = target = std::min(initial, limit);
    supported = capabilities.feedback;
}

bool AbrState::select(AbrChannel& channel, AbrMode choice, int newBase) {
    if (newBase < 500 || newBase > limit || channel.cancelled) return false;
    if (choice == AbrMode::Off && mode != AbrMode::Off) {
        if (remote && !acknowledged(object(channel.configure(R"({"enabled":false})")), false))
            return false;
        remote = false;
        mode = AbrMode::Off;
        // Disabling the controller and restoring the starting rate are two
        // operations. Keep the last confirmed target visible if restore fails.
        base = target;
    }
    if (newBase != target && !channel.setTarget(newBase)) return false;
    base = target = newBase;
    mode = choice;
    remote = mode != AbrMode::Off && supported && configure(channel, *this);
    // No further feedback after a refusal. /bitrate can still be used by
    // the local controller, including when the optional API is absent.
    return true;
}

bool AbrState::update(AbrChannel& channel, const Window& stats, unsigned rttMs, int localTarget) {
    if (mode == AbrMode::Off || channel.cancelled) return false;
    const auto bounds = range();
    if (localTarget) {
        if (localTarget < bounds.minimum || localTarget > bounds.maximum ||
            !channel.setTarget(localTarget)) return false;
        target = localTarget;
        return true;
    }
    const double frames = double(stats.received) + stats.lost;
    if (!remote || !frames || !std::isfinite(stats.decodedFps) || stats.decodedFps < 0) return false;
    const auto payload = "{\"packetLoss\":" + std::to_string(100.0 * stats.lost / frames) +
        ",\"rttMs\":" + std::to_string(rttMs) +
        ",\"decodeFps\":" + std::to_string(stats.decodedFps) +
        ",\"droppedFrames\":" + std::to_string(stats.lost) +
        ",\"currentBitrate\":" + std::to_string(target) + "}";
    auto response = channel.feedback(payload);
    if (channel.cancelled || (response.status != 200 && response.status != 400)) return false;
    auto reply = object(response.body);
    if (!reply) return false;
    if (response.status == 400) {
        // Foundation checks is_enabled before processing a feedback sample.
        // Only this explicit refusal guarantees no bitrate change took place.
        auto* error = json_string_value(json_object_get(reply.get(), "error"));
        if (!error || std::strcmp(error, "ABR not enabled for this client") ||
            json_object_size(reply.get()) != 1) return false;
        remote = supported = false;
        return true;
    }
    if (!json_is_true(json_object_get(reply.get(), "bitrateApplied"))) return false;
    auto* rate = json_object_get(reply.get(), "newBitrate");
    if (!rate) {
        // The server can discard ABR state while the video session survives.
        // This explicit no-op is safe to handle locally. An ambiguous failure
        // still stops the controller instead of replaying a possible change.
        auto* reason = json_string_value(json_object_get(reply.get(), "reason"));
        if (reason && !std::strcmp(reason, "ABR not enabled")) remote = supported = false;
        return true;
    }
    const auto kbps = json_integer_value(rate);
    if (kbps < bounds.minimum || kbps > bounds.maximum) return false;
    // v1 applies this action before acknowledging. Do not send it twice.
    target = int(kbps);
    return true;
}
}
