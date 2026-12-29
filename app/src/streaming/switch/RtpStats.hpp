// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <Limelight.h>
#include <fmt/format.h>
#include <iterator>
#include <string>

namespace switch_stats {
// Read existing atomic counters only during a detailed HUD refresh. The video
// queue counts expected shards for blocks it saw, not packets on the wire.
inline void appendRtpStats(std::string& text, bool active) {
    if (!active) return;
    RTP_VIDEO_STATS video{};
    RTP_AUDIO_STATS audio{};
    LiGetRTPVideoStats(&video);
    LiGetRTPAudioStats(&audio);
    fmt::format_to(std::back_inserter(text),
        "\nVideo packets expected | Data {} | Parity {}"
        "\nAudio packets {} | Recovered {} | Failed blocks {}",
        video.packetCountVideo, video.packetCountFec, audio.packetCountAudio,
        audio.packetCountFecRecovered, audio.packetCountFecFailed);
}
}
