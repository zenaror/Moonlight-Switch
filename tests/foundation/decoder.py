"""Exercise the production Switch decoder's statistics with the upstream fake clock."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import FFMPEG, FFMPEG_SCENARIOS, ROOT, method, stripped_header


SCENARIO = r"""
int main() {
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
    harness += stripped_header(ffmpeg / "IFFmpegVideoDecoder.hpp")
    harness += stripped_header(ffmpeg / "FFmpegVideoDecoder.hpp")
    harness += method(source, "int FFmpegVideoDecoder::submit_decode_unit(")
    harness += method(source, "VideoDecodeStats* FFmpegVideoDecoder::video_decode_stats()")
    harness += FFMPEG_SCENARIOS.split("VideoDecodeStats* FFmpegVideoDecoder::video_decode_stats()")[0]
    harness += method(FFMPEG_SCENARIOS, "int FFmpegVideoDecoder::decode(")
    with tempfile.TemporaryDirectory() as path:
        binary = Path(path) / "stats"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", *sys.argv[1:], "-pthread",
                        "-DPLATFORM_SWITCH", "-x", "c++", "-", "-o", str(binary)],
                       input=harness + SCENARIO, text=True, check=True)
        subprocess.run([str(binary)], check=True)
    print("PASS decoder")


if __name__ == "__main__":
    main()
