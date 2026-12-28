// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "Headset.hpp"
#include "../../foundation/Microphone.h"
#include <switch.h>
#include <borealis/core/logger.hpp>
#include <opus/opus.h>
#include <cstring>

namespace headset {
namespace {
std::atomic<State> mode{Off};
std::atomic_bool error{false};
std::thread worker;
std::atomic_uint sent{0};

bool capture() {
    char names[4][0x100]{};
    u32 count = 0;
    // libnx opens BuiltInHeadset by default. Refuse ambiguous device lists.
    if (R_FAILED(audinListAudioIns(names[0], 4, &count)) || count != 1 ||
        std::strncmp(names[0], "BuiltInHeadset", sizeof(names[0])) != 0 ||
        audinGetSampleRate() != 48000 || audinGetChannelCount() != 2 ||
        audinGetPcmFormat() != PcmFormat_Int16) return false;

    constexpr int frames = 960;
    alignas(4096) static int16_t pcm[3][2048];
    static AudioInBuffer buffers[3];
    for (int i = 0; i < 3; ++i) {
        buffers[i] = {nullptr, pcm[i], sizeof(pcm[i]), frames * 4, 0};
        if (R_FAILED(audinAppendAudioInBuffer(&buffers[i]))) return false;
    }
    int status;
    auto* encoder = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &status);
    if (!encoder) return false;
    opus_encoder_ctl(encoder, OPUS_SET_BITRATE(32000));
    bool ok = R_SUCCEEDED(audinStartAudioIn());
    if (ok) brls::Logger::info("Foundation mic: BuiltInHeadset PCM16 stereo 48000 Hz -> Opus mono 20 ms");
    while (ok && mode != Off) {
        AudioInBuffer* released = nullptr;
        u32 releasedCount = 0;
        if (R_FAILED(audinWaitCaptureFinish(&released, &releasedCount, 250000000))) {
            ok = false;
            break;
        }
        if (!released || !releasedCount) continue;
        if (mode == Live) {
            const auto* samples = static_cast<const int16_t*>(released->buffer);
            int16_t mono[frames];
            unsigned char packet[512];
            for (int i = 0; i < frames; ++i)
                mono[i] = (int(samples[i * 2]) + samples[i * 2 + 1]) / 2;
            const int n = opus_encode(encoder, mono, frames, packet, sizeof(packet));
            if (n <= 0) ok = false;
            else if (mode == Live) {
                if (foundationMicSend(packet, n) <= 0) ok = false;
                else if (sent.fetch_add(1, std::memory_order_relaxed) == 0)
                    brls::Logger::info("Foundation mic: first encrypted datagram sent, host reception unconfirmed");
            }
        }
        if (R_FAILED(audinAppendAudioInBuffer(released))) ok = false;
    }
    audinStopAudioIn();
    opus_encoder_destroy(encoder);
    return ok;
}
}
State state() { return mode; }
unsigned sentPackets() { return sent.load(std::memory_order_relaxed); }
bool failed() { return error.exchange(false); }
void stop() {
    mode = Off;
    if (worker.joinable()) worker.join();
    if (const unsigned total = sent.exchange(0))
        brls::Logger::info("Foundation mic: capture stopped after {} datagrams", total);
    foundationMicRequest(false);
}
void select(State next) {
    if (next == Off) { stop(); return; }
    if (!foundationMicReady()) { stop(); return; }
    if (mode == Off) stop();
    mode = next;
    brls::Logger::info("Foundation mic: {}", next == Live ? "transmit" : "muted");
    if (next == Live && !worker.joinable()) {
        worker = std::thread([] {
            bool ok = false;
            if (foundationMicOpen() == 0) {
                if (R_SUCCEEDED(audinInitialize())) {
                    ok = capture();
                    audinExit();
                }
                foundationMicClose();
            }
            if (!ok && mode != Off) {
                mode = Off;
                brls::Logger::error("Foundation mic: capture or transport failed");
                error = true;
            }
        });
    }
}
}
#endif
