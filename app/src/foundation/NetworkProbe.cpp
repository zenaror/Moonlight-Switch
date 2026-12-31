// SPDX-License-Identifier: GPL-3.0-or-later
#include "NetworkProbe.hpp"
#include <algorithm>
#include <cmath>
#include <jansson.h>
#include <memory>

namespace foundation {
size_t networkProbeBytes(const std::string& capabilities) {
    if (capabilities.size() > 32768) return 0;
    std::unique_ptr<json_t, decltype(&json_decref)> root(
        json_loadb(capabilities.data(), capabilities.size(), JSON_REJECT_DUPLICATES, nullptr),
        json_decref);
    if (!root || json_integer_value(json_object_get(root.get(), "version")) != 1) return 0;
    auto* probe = json_object_get(root.get(), "bandwidthProbe");
    if (!json_is_object(probe) || json_integer_value(json_object_get(probe, "version")) != 1)
        return 0;
    const auto* path = json_string_value(json_object_get(probe, "endpoint"));
    auto minimum = json_integer_value(json_object_get(probe, "minBytes"));
    auto maximum = json_integer_value(json_object_get(probe, "maxBytes"));
    if (!path || std::string_view(path) != probePath || minimum <= 0 ||
        maximum < minimum || minimum > json_int_t(maxProbeBytes)) return 0;
    auto* features = json_object_get(root.get(), "features");
    for (size_t i = 0; i < json_array_size(features); ++i) {
        const auto* feature = json_string_value(json_array_get(features, i));
        if (feature && std::string_view(feature) == "bandwidth-probe-v1") {
            // Foundation v1 stops sending after three seconds. At 2 Mbps
            // 512 KiB takes about 2.1 s, while 4 MiB would take 16.8 s.
            constexpr json_int_t preferred = 512 * 1024;
            return size_t(std::clamp(preferred, minimum, maximum));
        }
    }
    return 0;
}

ProbeSample::ProbeSample(size_t bytes, const std::string& token)
    : requested(bytes), nonce(token), valid(bytes && bytes <= maxProbeBytes && !token.empty()) {}

bool ProbeSample::header(std::string_view line) {
    if (!valid || received) return valid = false;
    const auto colon = line.find(':');
    if (colon == line.npos) return true;
    const auto key = line.substr(0, colon);
    auto value = line.substr(colon + 1);
    value.remove_prefix(std::min(value.size(), value.find_first_not_of(" \t")));
    value = value.substr(0, value.find_last_not_of(" \t\r\n") + 1);
    auto matches = [key](std::string_view name) {
        return key.size() == name.size() &&
            std::equal(key.begin(), key.end(), name.begin(), [](char a, char b) {
                return (a >= 'A' && a <= 'Z' ? a + ('a' - 'A') : a) == b;
            });
    };
    if (matches("x-bandwidth-probe-version")) {
        valid = !versionSeen && value == "1";
        versionSeen = true;
    } else if (matches("x-bandwidth-probe-nonce")) {
        valid = !nonceSeen && value == nonce;
        nonceSeen = true;
    }
    return valid;
}

bool ProbeSample::consume(size_t bytes) {
    if (!valid || !versionSeen || !nonceSeen || bytes > requested - received)
        return valid = false;
    received += bytes;
    return true;
}

ProbeResult ProbeSample::measure(double seconds, const std::array<double, 4>& ms) const {
    if (!valid || received != requested || seconds <= 0 || !std::isfinite(seconds)) return {};
    // As in V+, discard the cold request (TCP and TLS setup).
    for (size_t i = 1; i < ms.size(); ++i)
        if (ms[i] < 0 || !std::isfinite(ms[i])) return {};
    const double speed = received * 8.0 / 1e6 / seconds;
    if (!std::isfinite(speed)) return {};
    return {ProbeStatus::Complete, speed, (ms[1] + ms[2] + ms[3]) / 3,
            (std::abs(ms[2] - ms[1]) + std::abs(ms[3] - ms[2])) / 2};
}

double ProbeResult::startingMbps(double profileMbps) const {
    if (status != ProbeStatus::Complete || profileMbps <= 0) return 0;
    // Leave room for bursts and recovery. Never change a saved or live target.
    return std::floor(std::min(profileMbps, mbps * .65) * 2) * .5;
}
}
