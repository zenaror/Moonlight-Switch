// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <Limelight.h>
#include <fmt/format.h>
#include <iterator>
#include <optional>
#include <string>

namespace switch_stats {
inline void appendDecoderInput(std::string& text, std::optional<uint32_t> kbps) {
    if (kbps)
        fmt::format_to(std::back_inserter(text), " | Decoder input: {:.2f} Mbps", *kbps / 1000.0);
    else
        text += " | Decoder input: N/A";
}

// Read existing atomic counters only during a detailed HUD refresh. The video
// queue counts expected shards for blocks it saw, not packets on the wire.
inline void appendRtpStats(std::string& text, bool active, std::optional<int> frameKbps = {}) {
    if (!active) return;
    RTP_VIDEO_STATS video{};
    RTP_AUDIO_STATS audio{};
    LiGetRTPVideoStats(&video);
    LiGetRTPAudioStats(&audio);
    auto out = std::back_inserter(text);
    fmt::format_to(out, "\nVideo packets expected | Data {} | Parity {}",
        video.packetCountVideo, video.packetCountFec);
    if (frameKbps) {
        if (*frameKbps >= 0) fmt::format_to(out, " | Frame data {:.2f} Mbps", *frameKbps / 1000.);
        else text += " | Frame data N/A";
    }
    fmt::format_to(out, "\nAudio packets {} | Recovered {} | Failed blocks {}",
        audio.packetCountAudio, audio.packetCountFecRecovered, audio.packetCountFecFailed);
}
}
