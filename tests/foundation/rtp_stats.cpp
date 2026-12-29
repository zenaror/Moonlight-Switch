// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/streaming/switch/RtpStats.hpp"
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

int main() {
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
