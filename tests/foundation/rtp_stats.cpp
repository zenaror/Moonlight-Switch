// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/streaming/switch/RtpStats.hpp"
#include "../../app/src/streaming/switch/DecoderInput.hpp"
#include <cassert>

static RTP_VIDEO_STATS video;
static RTP_AUDIO_STATS audio;
static int videoReads, audioReads;

void LiGetRTPVideoStats(PRTP_VIDEO_STATS out) {
    ++videoReads;
    *out = video;
}

void LiGetRTPAudioStats(PRTP_AUDIO_STATS out) {
    ++audioReads;
    *out = audio;
}

static void checkDecoderInput() {
    switch_stats::DecoderInput rate;
    std::string text;
    switch_stats::appendDecoderInput(text, rate.kbps(0));
    assert(text == " | Decoder input: N/A");
    rate.submit(0, 500);
    rate.submit(500000, 750000);
    assert(!rate.kbps(999999));
    rate.submit(1000000, 1053750);
    text.clear();
    switch_stats::appendDecoderInput(text, rate.kbps(1000000));
    assert(text == " | Decoder input: 14.43 Mbps");
    assert(rate.kbps(3000000) == 14430);
    assert(!rate.kbps(3001000));
    rate.submit(35650000, 12345);
    assert(!rate.kbps(35650000));
    rate.submit(36650000, 1250000);
    assert(rate.kbps(36650000) == 10000);
    rate.reset();
    assert(!rate.kbps(36650000));

    // A real zero is possible on a mostly idle desktop. It is not N/A.
    const uint64_t wrap = (uint64_t{1} << 32) * 1000;
    rate.submit(wrap - 1200000, 100);
    rate.submit(wrap - 200000, 100);
    assert(rate.kbps(wrap + 100000) == 0);
    assert(!rate.kbps(wrap + 1801000));
    rate.submit(2000000, 20000);
    assert(!rate.kbps(2000000));
    rate.submit(3000000, 125000);
    assert(rate.kbps(3000000) == 1000);
    rate.submit(3000001, -1);
    assert(!rate.kbps(3000001));
}

int main() {
    checkDecoderInput();
    std::string text = "HUD";
    switch_stats::appendRtpStats(text, false);
    assert(text == "HUD" && !videoReads && !audioReads);
    video.packetCountVideo = 7035;
    video.packetCountFec = 1321;
    // The pinned implementation does not maintain recovered video packets.
    video.packetCountFecRecovered = 55;
    video.packetCountFecFailed = 99;
    audio.packetCountAudio = 6025;
    audio.packetCountFec = 229;
    audio.packetCountFecRecovered = 15;
    audio.packetCountFecFailed = 3;
    switch_stats::appendRtpStats(text, true);
    assert(videoReads == 1 && audioReads == 1);
    assert(text == "HUD\nVideo packets expected | Data 7035 | Parity 1321"
                   "\nAudio packets 6025 | Recovered 15 | Failed blocks 3");
    // New session and large counters. Never carry over a previous total.
    text.clear();
    audio = {};
    video = {};
    video.packetCountVideo = UINT32_MAX;
    switch_stats::appendRtpStats(text, true);
    assert(videoReads == 2 && audioReads == 2);
    assert(text == "\nVideo packets expected | Data 4294967295 | Parity 0"
                   "\nAudio packets 0 | Recovered 0 | Failed blocks 0");
    text.clear();
    switch_stats::appendRtpStats(text, true, 10716);
    assert(text == "\nVideo packets expected | Data 4294967295 | Parity 0 | Frame data 10.72 Mbps"
                   "\nAudio packets 0 | Recovered 0 | Failed blocks 0");
    text.clear();
    switch_stats::appendRtpStats(text, true, -1);
    assert(text.find("Frame data N/A\nAudio packets") != std::string::npos);
    text.clear();
    switch_stats::appendRtpStats(text, false, 5000);
    assert(text.empty());
}
