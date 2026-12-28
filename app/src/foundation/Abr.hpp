// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AdaptiveBitrate.hpp"
#include "Bitrate.hpp"
#include <atomic>
#include <memory>

namespace foundation {
struct HttpReply {
    long status = 0;
    std::string body;
};

// Per-stream, serialized transport. The caller cancels outstanding transfers
// when the paired session changes. No references to the client UI or decoder.
class AbrChannel {
public:
    std::atomic_bool cancelled{false};
    virtual ~AbrChannel() = default;
    virtual bool setTarget(int kbps) = 0;
    virtual std::string configure(const std::string& body) = 0;
    virtual HttpReply feedback(const std::string& body) = 0;
};
std::shared_ptr<AbrChannel> makeAbrChannel(const Endpoint& host);
AbrCapabilities parseAbrCapabilities(const std::string& body);
const char* abrName(AbrMode mode);

struct AbrState {
    AbrMode mode = AbrMode::Off;
    int base = 0, target = 0, limit = 0;
    bool supported = false, remote = false;

    AbrState() = default;
    AbrState(int initial, int deviceLimit, AbrCapabilities capabilities);
    AbrRange range() const { return abrRange(mode, base, limit); }
    bool select(AbrChannel& channel, AbrMode choice, int newBase);
    bool update(AbrChannel& channel, const Window& stats, unsigned rttMs, int localTarget);
};
}
