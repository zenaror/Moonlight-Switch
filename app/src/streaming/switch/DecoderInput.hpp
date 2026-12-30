// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <optional>

namespace switch_stats {
// Decoder callbacks produce one rate per second. The UI may continue to
// refresh after the callbacks stop. Publish the rate and its time together.
class DecoderInput {
    std::atomic<uint64_t> sample{0};
    std::atomic<uint64_t> host{0};
    uint64_t startUs = UINT64_MAX;
    uint64_t bytes = 0;
    uint64_t hostTenths = 0, hostCount = 0;

public:
    void reset() {
        startUs = UINT64_MAX;
        bytes = 0;
        hostTenths = hostCount = 0;
        sample.store(0, std::memory_order_relaxed);
        host.store(0, std::memory_order_relaxed);
    }

    void submit(uint64_t nowUs, int length, uint16_t hostDelay = 0) {
        if (nowUs < startUs || nowUs - startUs > 2000000 || length <= 0) {
            // Never average the first frame after a long pause with the
            // bytes left in the previous, incomplete window.
            reset();
            if (length > 0) startUs = nowUs;
            return;
        }
        bytes += static_cast<unsigned>(length);
        // DECODE_UNIT reports tenths of a millisecond. Zero means the
        // host omitted the measurement or repeated the frame.
        if (hostDelay) {
            hostTenths += hostDelay;
            ++hostCount;
        }
        const auto elapsed = nowUs - startUs;
        if (elapsed < 1000000) return;
        const uint64_t kbps = bytes * 8000 / elapsed;
        // As in the frame data counter, a zero low word means unavailable.
        const uint64_t value = kbps < UINT32_MAX ? ((nowUs / 1000) << 32) | (kbps + 1) : 0;
        sample.store(value, std::memory_order_relaxed);
        const uint64_t tenths = hostCount ? (hostTenths + hostCount / 2) / hostCount : 0;
        host.store(tenths ? ((nowUs / 1000) << 32) | tenths : 0, std::memory_order_relaxed);
        hostTenths = hostCount = 0;
        startUs = nowUs;
        bytes = 0;
    }

    std::optional<uint32_t> kbps(uint64_t nowUs) const {
        const uint64_t value = sample.load(std::memory_order_relaxed);
        const uint32_t ageMs = uint32_t(nowUs / 1000) - uint32_t(value >> 32);
        if (!value || ageMs > 2000) return std::nullopt;
        return uint32_t(value) - 1;
    }

    std::optional<double> hostMs(uint64_t nowUs) const {
        const uint64_t value = host.load(std::memory_order_relaxed);
        if (!value || uint32_t(nowUs / 1000) - uint32_t(value >> 32) > 2000) return {};
        return uint32_t(value) / 10.;
    }
};
}
