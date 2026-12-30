"""Exercise the Switch decoder's statistics and output recovery with a fake clock."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import FFMPEG, FFMPEG_SCENARIOS, ROOT, method, stripped_header


SCENARIO = r"""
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
    harness += method(FFMPEG_SCENARIOS, "int FFmpegVideoDecoder::decode(")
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
