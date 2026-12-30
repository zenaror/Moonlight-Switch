"""Exercise the Switch decoder's statistics and output recovery with a fake clock."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import FFMPEG, FFMPEG_SCENARIOS, ROOT, method, stripped_header


SCENARIO = r"""
static void checkRenderContinuity() {
    // The receiver samples after packet delivery. A complete unit just past
    // ten seconds can beat that poll even though the codec produces nothing.
    for (int jitter : {1, 50, 100, 250, 499}) {
        for (int scenario = 0; scenario < 10; ++scenario) {
            FFmpegVideoDecoder d;
            char byte = 0;
            LENTRY e{nullptr, &byte, 1};
            DECODE_UNIT u{1, &e, 0, 0, 0};
            negotiated = scenario != 2;
            restarts = flushes = 0;
            auto submit = [&](int ms, bool picture) {
                nowUs = 1000000ULL + ms * 1000ULL;
                u.receiveTimeUs = nowUs;
                ++u.frameNumber;
                decodedResult = picture;
                return d.submit_decode_unit(&u);
            };
            assert(submit(0, true) == DR_OK);
            const int first = 10000 - jitter;
            d.note_render_tick(1000 + first);
            assert(submit(first, false) == DR_OK);
            for (int ms = first + 250; ms <= 20000; ms += 250) {
                if (scenario == 3 && ms < 14000) continue; // late start
                if (scenario == 4 && ms > 18000) continue; // stale at the end
                if (scenario == 5 && ms > 14000 && ms < 16000) continue;
                if (ms == first + 500) {
                    if (scenario == 6) {
                        d.set_output_suspended(true);
                        d.set_output_suspended(false);
                    }
                    if (scenario == 7) d.set_output_suspended(true);
                    if (scenario == 8) d.note_render_tick(1000 + ms + 500);
                }
                d.note_render_tick(1000 + ms);
            }
            assert(!restarts); // UI ticks may not initiate recovery
            assert(submit(20000, scenario == 1) == DR_OK);
            assert(restarts == int(scenario == 0 || scenario == 9));
            if (scenario == 9) {
                for (int i = 1; i <= 16; ++i)
                    assert(submit(20000 + i*10000 - (i%2)*jitter, false) == DR_OK);
                assert(restarts == 1 && !flushes);
            }
        }
    }
}

static void checkSparseOutput() {
    negotiated = true;
    for (int gap : {500, 1000, 1001, 1500, 2000, 3500, 4900, 5000, 5500, 8500, 10000}) {
        for (int scenario = 0; scenario < 4; ++scenario) {
            FFmpegVideoDecoder d;
            char byte = 0;
            LENTRY e{nullptr, &byte, 1};
            DECODE_UNIT u{1, &e, 0, 0, 0};
            negotiated = scenario != 3;
            restarts = flushes = 0;
            for (int i = 0; i <= 16; ++i) {
                nowUs = 1000000ULL + i * 1000ULL * gap;
                u.receiveTimeUs = nowUs;
                ++u.frameNumber;
                // Even the same pixels are real progress if a new frame
                // was decoded. A frame at the deadline wins over a timeout.
                decodedResult = scenario == 1 || (scenario == 2 && i * gap >= 10000);
                const int firstCheck = (5000 + gap - 1) / gap;
                const int timeout = (10000 + gap - 1) / gap;
                const bool refresh = (scenario == 0 || scenario == 2) &&
                                     i == firstCheck && firstCheck < timeout;
                assert(d.submit_decode_unit(&u) == (refresh ? DR_NEED_IDR : DR_OK));
                assert(restarts == int(scenario == 0 && i >= timeout));
            }
            assert(flushes == int((scenario == 0 || scenario == 2) && gap < 10000));
        }
    }
    // Losing and regaining focus can occur entirely between decoder calls.
    // A suspended decoder can also continue receiving input in the background.
    negotiated = true;
    for (int scenario = 0; scenario < 5; ++scenario) {
        FFmpegVideoDecoder d;
        char byte = 0;
        LENTRY e{nullptr, &byte, 1};
        DECODE_UNIT u{1, &e, 0, 0, 0};
        restarts = flushes = decodedResult = 0;
        auto tick = [&](int ms) {
            nowUs = 1000000ULL + ms * 1000ULL;
            u.receiveTimeUs = nowUs;
            ++u.frameNumber;
            return d.submit_decode_unit(&u);
        };
        assert(tick(0) == DR_OK && tick(5000) == DR_NEED_IDR && tick(9900) == DR_OK);
        int start = 10100;
        if (scenario < 2) {
            d.set_output_suspended(true);
            if (scenario == 1) {
                for (int i = 0; i < 30; ++i) assert(tick(start + 500*i) == DR_OK);
                start += 15000;
            }
            d.set_output_suspended(false);
        } else if (scenario == 4) {
            pauseDuringDecode = true;
            assert(tick(start) == DR_OK);
            start += 8500;
        } else {
            start = scenario == 2 ? 19901 : 100; // receiver timeout or clock rollback
        }
        assert(tick(start) == DR_OK && tick(start + 4999) == DR_OK);
        assert(tick(start + 5000) == DR_NEED_IDR && tick(start + 9999) == DR_OK);
        assert(!restarts && flushes == 2);
        assert(tick(start + 10000) == DR_OK && restarts == 1);
    }
}

static void checkOutputRecovery() {
    // Keep delivering complete decode units, even when the codec returns no
    // picture. A reconnect is asynchronous, so more callbacks may follow.
    for (int fps : {30, 40, 60}) {
        for (int scenario = 0; scenario < 9; ++scenario) {
            FFmpegVideoDecoder decoder;
            char byte = 0;
            LENTRY entry{nullptr, &byte, 1};
            DECODE_UNIT unit{1, &entry, 0, 0, 0};
            negotiated = scenario != 1;
            restarts = flushes = 0;
            auto submit = [&](int64_t t, int frames) {
                nowUs = 1000000 + t;
                unit.receiveTimeUs = nowUs;
                ++unit.frameNumber;
                decodedResult = frames;
                return decoder.submit_decode_unit(&unit);
            };
            assert(submit(0, 1) == DR_OK);
            const int idr = 5 * fps, deadline = 10 * fps;
            int requests = 0;
            for (int i = 0; i <= 35 * fps; ++i) {
                int64_t at = 1000000LL * i / fps;
                int frames = 0;
                switch (scenario) {
                    case 0: break;  // no output, even after an IDR
                    case 1: break;  // no negotiated Foundation FEC
                    case 2: frames = i % (4 * fps) == 0; break;
                    case 3: frames = i >= deadline; break;
                    case 4:  // sleep after an IDR request
                        if (i >= deadline) at += 30000000;
                        frames = i >= deadline + fps;
                        break;
                    case 5: frames = i % 5 == 0 ? -1 : 0; break;
                    case 6: frames = i >= idr ? 2 : 0; break;
                    case 7:  // two short stalls separated by one good picture
                        frames = i == idr + 1 || i >= 2 * idr;
                        break;
                    case 8: frames = i < 10 ? -1 : 0; break;
                }
                const int result = submit(at, frames);
                const bool refresh = (scenario == 0 || scenario == 3 ||
                                      scenario == 4 || scenario == 7) && i == idr;
                assert(result == (frames < 0 || refresh ? DR_NEED_IDR : DR_OK));
                requests += result == DR_NEED_IDR;
                const bool timedOut = (scenario == 0 || scenario == 5) && i >= deadline;
                assert(restarts == int(timedOut || (scenario == 8 && i >= 9)));
            }
            assert(flushes == requests);
        }
    }
    nowUs = 1000000;
    negotiated = true;
    flushes = restarts = decodeCalls = 0;
    decodedResult = 1;
}

int main() {
    checkRenderContinuity();
    checkSparseOutput();
    checkOutputRecovery();
    FFmpegVideoDecoder decoder;
    char byte = 0;
    LENTRY entry{nullptr, &byte, 1};
    DECODE_UNIT unit{1, &entry, 1, LiGetMicroseconds(), 0};
    auto publish = [&] {
        // One skipped frame per interval. The fake decoder costs 250 us.
        nowUs += 510000;
        unit.frameNumber += 2;
        unit.receiveTimeUs = LiGetMicroseconds();
        assert(decoder.submit_decode_unit(&unit) == DR_OK);
    };
    auto check = [](const VideoDecodeStats& stats) {
        assert(stats.total_received_frames == stats.network_dropped_frames + 1);
        assert(stats.total_received_frames == stats.total_decoded_frames);
        assert(stats.total_decode_time == 250ULL * stats.total_decoded_frames);
        assert(std::isfinite(stats.current_received_fps));
        assert(std::isfinite(stats.current_decoded_fps));
        assert(stats.session_decoding_time == 0.25f);
        assert(std::isfinite(stats.session_receive_time));
        assert(std::isfinite(stats.session_decoder_delay));
    };
    assert(decoder.submit_decode_unit(&unit) == DR_OK);
    publish();
    const auto* first = decoder.video_decode_stats();
    check(*first);
    const auto firstTime = LiGetMillis();
    assert(first->publishedAtMs == firstTime && first->recent(firstTime));
    assert(first->recent(firstTime + 2000));
    assert(!first->recent(firstTime + 2001));
    assert(!first->recent(firstTime - 1) && !VideoDecodeStats{}.recent(firstTime));
    assert(first->total_received_frames == 2);
    publish();
    // The producer must not overwrite storage while the UI copies it.
    assert(first->total_received_frames == 2);
    const auto second = *decoder.video_decode_stats();
    check(second);
    assert(second.publishedAtMs > firstTime && second.recent(LiGetMillis()));
    assert(second.total_received_frames == 3 && second.network_dropped_frames == 2);
    // A quiet desktop may deliver a single frame after a half second gap.
    assert(second.current_received_fps > 1.9f && second.current_received_fps < 2.0f);
    assert(decoder.video_decode_stats()->total_received_frames == 3);
    std::atomic<bool> done{false};
    std::thread producer([&] {
        for (int i = 0; i < 4096; ++i) publish();
        done = true;
    });
    do { check(*decoder.video_decode_stats()); } while (!done);
    producer.join();
    check(*decoder.video_decode_stats());
    assert(decoder.video_decode_stats()->total_received_frames == 4099);
}
"""


def main():
    ffmpeg = ROOT / "app/src/streaming/ffmpeg"
    source = (ffmpeg / "FFmpegVideoDecoder.cpp").read_text()
    harness = FFMPEG + "\n#include <atomic>\n#include <cmath>\n#include <mutex>\n#include <thread>\n"
    harness += '#include "VideoProgress.h"\n'
    harness += 'static bool negotiated; bool foundationFecActive() { return negotiated; }\n'
    harness += stripped_header(ffmpeg / "IFFmpegVideoDecoder.hpp")
    harness += stripped_header(ffmpeg / "FFmpegVideoDecoder.hpp")
    harness += method(source, "int FFmpegVideoDecoder::submit_decode_unit(")
    harness += method(source, "VideoDecodeStats* FFmpegVideoDecoder::video_decode_stats()")
    harness += FFMPEG_SCENARIOS.split("VideoDecodeStats* FFmpegVideoDecoder::video_decode_stats()")[0]
    harness += "static bool pauseDuringDecode;\n"
    codec = method(FFMPEG_SCENARIOS, "int FFmpegVideoDecoder::decode(")
    assert codec.count("++decodeCalls;") == 1
    harness += codec.replace("++decodeCalls;", """
    ++decodeCalls;
    if (pauseDuringDecode) {
        set_output_suspended(true);
        nowUs += 8500000;
        set_output_suspended(false);
        pauseDuringDecode = false;
    }""")
    with tempfile.TemporaryDirectory() as path:
        binary = Path(path) / "stats"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", *sys.argv[1:], "-pthread",
                        "-DPLATFORM_SWITCH", "-I", str(ROOT / "app/src/foundation"),
                        "-x", "c++", "-", "-o", str(binary)],
                       input=harness + SCENARIO, text=True, check=True)
        subprocess.run([str(binary)], check=True)
    print("PASS decoder")


if __name__ == "__main__":
    main()
