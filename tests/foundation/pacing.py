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

static std::vector<int64_t> replay(bool enabled, bool transfer) {
    auto& q = AVFrameHolder::instance();
    q.cleanup();
    q.prepare(60, transfer);
    q.collectTiming(enabled);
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
        bool used = false;
        int64_t shown = -1;
        q.get([&](AVFrame* frame) { shown = frame->pts; }, &used);
        trace.push_back(used ? shown : -shown);
        trace.push_back(q.getFrameQueueSize());
    }
    auto s = q.getTiming();
    if (enabled) {
        assert(s.draws.count == 17999 && s.draws.p95() == 17);
        assert(s.draws.over25 == 200 && s.draws.maxUs == 33000);
        assert(s.reports == 200 && s.slowAfterReport == 200);
        assert(s.pushes.count && s.pushes.maxUs > 64000);
        assert(s.trims >= 5 && s.trims <= q.getFrameQueuePacingSkipStat());
        auto holds = std::accumulate(s.holds.begin(), s.holds.end(), size_t(0));
        assert(holds && holds == q.getFrameQueueScheduledHoldStat());
    } else {
        assert(!s.draws.count && !s.pushes.count && !s.trims && !s.reports);
    }
    assert(q.getFrameQueueOverflowDropStat() > 0);
    assert(q.getFrameCounter().latencyMs >= 8.0);
    q.cleanup();
    assert(!q.getTiming().draws.count && !q.getTiming().reports);
    return trace;
}
int main() {
    switch_stats::Intervals sparse;
    assert(!sparse.p95());
    for (int i = 0; i < 95; ++i) sparse.add(25ms);
    for (int i = 0; i < 5; ++i) sparse.add(100ms);
    assert(sparse.p95() == 25 && sparse.over25 == 5);
    sparse.add(101ms);
    assert(sparse.p95() == sparse.overflow && sparse.over25 == 6);
    for (bool transfer : {false, true}) {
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
