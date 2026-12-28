// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Bitrate.hpp"
#include <array>
#include <atomic>
#include <string_view>

namespace foundation {
constexpr size_t maxProbeBytes = 4 * 1024 * 1024;
constexpr char probeCapabilitiesPath[] = "/api/network/capabilities";
constexpr char probePath[] = "/api/network/probe";

// A zero size means the host did not offer the supported v1 contract.
size_t networkProbeBytes(const std::string& capabilities);
enum class ProbeStatus { Failed, Streaming, Limited, Complete };
struct ProbeResult {
    ProbeStatus status = ProbeStatus::Failed;
    double mbps = 0, responseMs = 0, variationMs = 0;
    double startingMbps(double profileMbps) const;
};

// Only count the binary body. Reject a stale response, truncation and overruns.
class ProbeSample {
    size_t requested, received = 0;
    std::string nonce;
    bool versionSeen = false, nonceSeen = false, valid = true;
public:
    ProbeSample(size_t bytes, const std::string& token);
    bool header(std::string_view line);
    bool consume(size_t bytes);
    ProbeResult measure(double seconds, const std::array<double, 4>& requestsMs) const;
};

bool supportsNetworkProbe(const Endpoint& host);
ProbeResult runNetworkProbe(const Endpoint& host, const std::atomic_bool& cancelled);
}
