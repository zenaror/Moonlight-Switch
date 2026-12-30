// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace switch_stats {
// The local clock can repeat an old frame at 60 Hz. Record only the times
// at which the renderer gets a new frame, using the existing queue clock.
class PresentedIntervals {
    using Clock = std::chrono::steady_clock;
    Clock::time_point last{};
    std::array<uint32_t, 240> gaps{};
    size_t used = 0, next = 0;
public:
    void present(Clock::time_point now) {
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(now - last).count();
        if (last == Clock::time_point{} || us <= 0 || us > 2000000) {
            used = next = 0;
        } else {
            gaps[next] = uint32_t(us);
            next = (next + 1) % gaps.size();
            used = std::min(used + 1, gaps.size());
        }
        last = now;
    }

    std::optional<double> onePercentLow(Clock::time_point now) const {
        if (used < 100 || now < last || now - last > std::chrono::seconds(2)) return {};
        auto sorted = gaps;
        const auto p99 = sorted.begin() + (used - 1 - used / 100);
        std::nth_element(sorted.begin(), p99, sorted.begin() + used);
        return 1000000. / *p99;
    }
};

// Sample the existing queue timestamps only while detailed stats are on.
// One millisecond per bucket, with the last bucket covering gaps over 64 ms.
struct Intervals {
    static constexpr unsigned overflow = 65;
    std::array<uint32_t, overflow + 1> bins{};
    uint32_t count = 0, over25 = 0;
    int64_t maxUs = 0;
    // Keep the actual duration: 59.94 and 60 Hz both land in the 17 ms bin.
    uint64_t totalNs = 0;

    void add(std::chrono::nanoseconds elapsed) {
        if (elapsed.count() <= 0) return;
        totalNs += static_cast<uint64_t>(elapsed.count());
        const auto ms = std::chrono::ceil<std::chrono::milliseconds>(elapsed).count();
        ++bins[std::min<int64_t>(ms, overflow)];
        ++count;
        if (ms > 25) ++over25;
        maxUs = std::max<int64_t>(maxUs, elapsed.count() / 1000);
    }

    unsigned p95() const {
        uint64_t total = 0;
        for (unsigned i = 0; i <= overflow; ++i) {
            total += bins[i];
            if (total * 100 >= uint64_t(count) * 95) return i;
        }
        return overflow;
    }
};

struct FrameTiming {
    Intervals draws, pushes;
    std::chrono::steady_clock::time_point lastPush{};
    std::array<uint32_t, 4> holds{};
    uint32_t trims = 0, reports = 0, slowAfterReport = 0;
    bool afterReport = false;

    void push(std::chrono::steady_clock::time_point now) {
        if (lastPush != std::chrono::steady_clock::time_point{}) pushes.add(now - lastPush);
        lastPush = now;
    }
    void draw(std::chrono::nanoseconds elapsed) {
        draws.add(elapsed);
        if (afterReport) {
            ++reports;
            if (elapsed > std::chrono::milliseconds(25)) ++slowAfterReport;
            afterReport = false;
        }
    }
    void hold(size_t depth) { ++holds[std::min<size_t>(depth, 3)]; }
};
}
