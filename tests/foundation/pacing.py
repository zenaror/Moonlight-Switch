"""Replay the same synthetic timing through the real frame queue with the HUD off and on."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

src = Path(__file__).resolve().parents[2] / "app/src"
stream = src / "streaming"
scenario = r"""
#include <cassert>
#include <vector>
#include <numeric>
using namespace std::chrono_literals;
using Presentation = AVFrameHolder::Presentation;
static bool accept(AVFrame*) { return true; }

static void rejected(bool transfer) {
    auto& q = AVFrameHolder::instance();
    q.cleanup();
    q.prepare(60, transfer);
    q.collectPresented(true);
    nowForTest = std::chrono::steady_clock::time_point{} + 1s;
    auto push = [&](int64_t pts) {
        AVFrame frame{pts};
        q.recordArrival(pts, nowForTest - 11ms);
        if (transfer) q.pushTransferred(new AVFrame(frame));
        else q.push(&frame);
    };
    auto reject = [&](AVFrame*) {
        // The decoder must be able to take the lock during the draw.
        (void)q.getFrameQueueSize();
        return false;
    };
    assert(q.present(accept) == Presentation::Empty);
    for (int i = 0; i < 121; ++i) {
        nowForTest += 16667us;
        for (int j = 0; j < (i ? 1 : 3); ++j) push(10*i+j+1);
        assert(q.present(reject) == Presentation::Rejected);
    }
    const auto c = q.getFrameCounter();
    assert(!q.getFrameQueueLocalClockPacedFrameStat() && !c.presented);
    assert(c.skipped == 60 && c.latencyMs < 0 && !q.onePercentLow(nowForTest));
    assert(q.getFrameDropStat() == 120 && !q.getFrameQueuePacingSkipStat());
    assert(!q.getFrameQueueOverflowDropStat());
    q.cleanup();
    q.prepare(60, transfer);
    for (int i = 1; i <= 3; ++i) push(i);
    assert(q.present(reject) == Presentation::Rejected);
    assert(!q.getFrameDropStat()); // a retry can still show the same frame
    nowForTest += 15ms;
    assert(q.present(accept) == Presentation::NewFrame);
    nowForTest += 15ms;
    assert(q.present(accept) == Presentation::Repaint);
    assert(q.getFrameQueueLocalClockPacedFrameStat() == 1 && !q.getFrameDropStat());
    nowForTest += 1s;
    (void)q.present(accept);
    assert(q.getFrameCounter().presented == 1 && q.getFrameCounter().latencyMs == 26.0);
    q.cleanup();
}

static std::vector<int64_t> replay(bool enabled, bool transfer) {
    auto& q = AVFrameHolder::instance();
    q.cleanup();
    q.prepare(60, transfer);
    q.collectTiming(enabled);
    q.collectPresented(enabled);
    nowForTest = std::chrono::steady_clock::time_point{} + 1s;
    int64_t pts = 0;
    std::vector<int64_t> trace;
    // Five minutes of regular draws, short bursts, starvation and resyncs.
    for (int i = 0; i < 18000; ++i) {
        if (i % 90 == 3) q.markFeedback();
        nowForTest += i % 90 == 3 ? 33ms : 16667us;
        const int batch = !i ? 8 : i % 401 == 0 ? 11 : i % 70 < 4 ? 0 : i % 70 == 4 ? 5 : 1;
        for (int j = 0; j < batch; ++j) {
            AVFrame frame{++pts};
            q.recordArrival(pts, nowForTest - 8ms);
            if (transfer) q.pushTransferred(new AVFrame(frame));
            else q.push(&frame);
        }
        int64_t shown = -1;
        auto result = q.present([&](AVFrame* frame) { shown = frame->pts; return true; });
        trace.push_back(result == Presentation::NewFrame ? shown : -shown);
        trace.push_back(q.getFrameQueueSize());
    }
    auto s = q.getTiming();
    if (enabled) {
        assert(s.draws.count == 17999 && s.draws.p95() == 17);
        assert(s.draws.totalNs == 200ULL * 33000000 + 17799ULL * 16667000);
        assert(s.draws.over25 == 200 && s.draws.maxUs == 33000);
        assert(s.reports == 200 && s.slowAfterReport == 200);
        assert(s.pushes.count && s.pushes.maxUs > 64000);
        assert(s.trims >= 5 && s.trims <= q.getFrameQueuePacingSkipStat());
        auto holds = std::accumulate(s.holds.begin(), s.holds.end(), size_t(0));
        assert(holds && holds == q.getFrameQueueScheduledHoldStat());
    } else {
        assert(!s.draws.count && !s.pushes.count && !s.trims && !s.reports);
        assert(!s.draws.totalNs && !s.pushes.totalNs);
    }
    assert(q.getFrameQueueOverflowDropStat() > 0);
    assert(q.getFrameCounter().latencyMs >= 8.0);
    const auto low = q.onePercentLow(nowForTest);
    assert(bool(low) == enabled);
    if (low) assert(*low > 0 && *low < 60);
    // A repaint must not keep the last measured latency alive forever.
    for (int i = 0; i < 180; ++i) {
        nowForTest += 16667us;
        (void)q.present(accept);
    }
    assert(!q.getFrameCounter().presented && q.getFrameCounter().latencyMs < 0);
    assert(!q.onePercentLow(nowForTest));
    q.collectPresented(false);
    for (int i = 0; i < 120; ++i) {
        nowForTest += 16667us;
        AVFrame frame{++pts};
        q.recordArrival(pts, nowForTest - 12ms);
        if (transfer) q.pushTransferred(new AVFrame(frame));
        else q.push(&frame);
        (void)q.present(accept);
    }
    assert(q.getFrameCounter().presented && q.getFrameCounter().latencyMs >= 12.0);
    q.cleanup();
    assert(!q.getTiming().draws.count && !q.getTiming().reports);
    return trace;
}
static void clocks(int sourceMilliHz, int jitterUs, int phaseUs = 0) {
    auto& q = AVFrameHolder::instance();
    q.cleanup();
    q.prepare(60, true);
    q.collectTiming(true);
    const auto start = std::chrono::steady_clock::time_point{} + 1s;
    int64_t pts = 0;
    auto first = start, last = start;
    int shows = 0, prevDraw = -1;
    size_t skips = 0;
    for (int i = 0; i < 18000; ++i) {
        if (i == 240) skips = q.getFrameQueuePacingSkipStat();
        const auto draw = start + std::chrono::nanoseconds(i * 1000000000LL / 60);
        for (;;) {
            // Alternate the delay in blocks, without changing the long-term rate.
            const auto next = start + std::chrono::nanoseconds(pts * 1000000000000LL / sourceMilliHz)
                              + std::chrono::microseconds(phaseUs + (pts % 32 < 16 ? -jitterUs : jitterUs));
            if (next > draw) break;
            if (!pts) first = next;
            nowForTest = last = next;
            q.recordArrival(++pts, next - 8ms);
            q.pushTransferred(new AVFrame{pts});
        }
        nowForTest = draw;
        const bool consumed = q.present(accept) == Presentation::NewFrame;
        if (consumed && i >= 240) {
            if (sourceMilliHz == 30000 && !jitterUs && prevDraw >= 0) assert(i - prevDraw == 2);
            prevDraw = i;
            ++shows;
        }
    }
    // Discard four seconds of warm-up. Jitter alone shouldn't cause pairs
    // of repeated and skipped frames. A 59.94 Hz source still needs holds.
    assert(q.getFrameQueuePacingSkipStat() == skips);
    const double expected = (18000 - 240) * sourceMilliHz / 60000.;
    assert(std::abs(shows - expected) < 2.);
    const auto timing = q.getTiming();
    assert(timing.draws.count == 17999 && timing.draws.totalNs == 17999ULL * 1000000000 / 60);
    assert(timing.pushes.count == pts - 1);
    assert(timing.pushes.totalNs == uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(last - first).count()));
    assert(!q.getFrameQueueEmptyStat() && !q.getFrameQueueOverflowDropStat());
    if (!jitterUs && sourceMilliHz > 30000) {
        assert(timing.pushes.p95() == 17 && timing.draws.p95() == 17);
        const double rate = 1e9 * timing.pushes.count / timing.pushes.totalNs;
        assert(std::abs(rate - sourceMilliHz / 1000.) < 0.0001);
    }
    q.cleanup();
}

int main() {
    for (int phase : {0, 1000, 6400, 8300, 15200})
        for (int jitter : {0, 4000, 7000})
            for (int rate : {60000, 59940, 30000})
                clocks(rate, jitter, phase);
    switch_stats::Intervals sparse;
    sparse.add(-1ns);
    sparse.add(0ns);
    assert(!sparse.count && !sparse.totalNs);
    assert(!sparse.p95());
    for (int i = 0; i < 95; ++i) sparse.add(25ms);
    for (int i = 0; i < 5; ++i) sparse.add(100ms);
    assert(sparse.p95() == 25 && sparse.over25 == 5);
    sparse.add(101ms);
    assert(sparse.p95() == sparse.overflow && sparse.over25 == 6);
    for (bool transfer : {false, true}) {
        rejected(transfer);
        const auto ref = replay(false, transfer);
        assert(ref == replay(true, transfer));
    }
}
"""

with tempfile.TemporaryDirectory() as directory:
    tmp = Path(directory)
    (tmp / "libavcodec").mkdir()
    (tmp / "libavcodec/avcodec.h").write_text("""
        struct AVFrame { int64_t pts = 0; };
        static AVFrame* av_frame_alloc(){ return new AVFrame; }
        static void av_frame_free(AVFrame** f){ delete *f; *f = nullptr; }
        static void av_frame_unref(AVFrame* f){ f->pts = 0; }
        static int av_frame_ref(AVFrame* dest, AVFrame* src){ *dest = *src; return 0; }
    """)
    (tmp / "Settings.hpp").write_text("""
        struct Settings {
            static Settings& instance(){ static Settings s; return s; }
            size_t frames_queue_size() const { return 3; }
        };
    """)
    implementation = (stream / "AVFrameHolder.cpp").read_text()
    code = "#include <chrono>\nstatic std::chrono::steady_clock::time_point nowForTest;\n"
    code += implementation.replace("std::chrono::steady_clock::now()", "nowForTest")
    binary = tmp / "pacing"
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", *sys.argv[1:], "-pthread",
                    "-DPLATFORM_SWITCH", "-I" + directory, "-I" + str(src / "utils"),
                    "-I" + str(stream), "-x", "c++", "-", "-o", str(binary)],
                   input=code + scenario, text=True, check=True)
    subprocess.run([str(binary)], check=True)
print("PASS pacing")
