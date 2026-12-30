// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "Headset.hpp"
#include "MicGain.hpp"
#include "../../foundation/Microphone.h"
#include <switch.h>
#include <borealis/core/logger.hpp>
#include <opus/opus.h>
#include <algorithm>
#include <cstring>

namespace headset {
namespace {
std::atomic<State> mode{Off};
std::atomic_bool error{false};
std::thread worker;
std::atomic_uint sent{0};
std::atomic_uint interval{0}, peak{0};
std::atomic_uint level{0};
std::atomic_int gain{0};

unsigned activeInterval() {
    const unsigned id = interval.load();
    return mode == Live ? id : 0;
}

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
    // A buffer may have captured muted samples even when it is released live.
    // Only forward blocks submitted and completed in one uninterrupted interval.
    unsigned submitted[3]{}, encodedInterval = 0;
    MicGain limiter;
    auto append = [&](int index) {
        submitted[index] = activeInterval();
        return R_SUCCEEDED(audinAppendAudioInBuffer(&buffers[index]));
    };
    for (int i = 0; i < 3; ++i) {
        buffers[i] = {nullptr, pcm[i], sizeof(pcm[i]), frames * 4, 0};
        if (!append(i)) return false;
    }
    int status;
    auto* encoder = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &status);
    if (!encoder) return false;
    bool ok = opus_encoder_ctl(encoder, OPUS_SET_BITRATE(32000)) == OPUS_OK &&
              R_SUCCEEDED(audinStartAudioIn());
    if (ok) brls::Logger::info("Foundation mic: BuiltInHeadset PCM16 stereo 48000 Hz -> Opus mono 20 ms");
    while (ok && mode != Off) {
        AudioInBuffer* released = nullptr;
        u32 releasedCount = 0;
        if (R_FAILED(audinWaitCaptureFinish(&released, &releasedCount, 250000000))) {
            ok = false;
            break;
        }
        if (!released || !releasedCount) continue;
        int index = 0;
        while (index < 3 && released != &buffers[index]) ++index;
        if (index == 3) { ok = false; break; }
        const unsigned id = submitted[index];
        if (id && activeInterval() == id) {
            if (encodedInterval && encodedInterval != id &&
                opus_encoder_ctl(encoder, OPUS_RESET_STATE) != OPUS_OK) {
                ok = false;
                break;
            }
            if (encodedInterval != id) limiter = {};
            encodedInterval = id;
            const auto* samples = static_cast<const int16_t*>(released->buffer);
            int16_t mono[frames];
            unsigned char packet[512];
            int maximum = 0;
            for (int i = 0; i < frames; ++i) {
                const int sample = (int(samples[i * 2]) + samples[i * 2 + 1]) / 2;
                mono[i] = sample;
                maximum = std::max(maximum, sample < 0 ? -sample : sample);
            }
            const int output = limiter.process(mono, frames, maximum, gain.load(std::memory_order_relaxed));
            const int n = opus_encode(encoder, mono, frames, packet, sizeof(packet));
            if (n <= 0) ok = false;
            else if (activeInterval() == id) {
                peak = maximum;
                level = output;
                if (foundationMicSend(packet, n) <= 0) ok = false;
                else if (sent.fetch_add(1, std::memory_order_relaxed) == 0)
                    brls::Logger::info("Foundation mic: first encrypted datagram sent, host reception unconfirmed");
            }
        }
        if (ok && mode != Off && !append(index)) ok = false;
    }
    audinStopAudioIn();
    opus_encoder_destroy(encoder);
    return ok;
}
}
State state() { return mode; }
unsigned inputPeak() { return mode == Live ? peak.load() : 0; }
unsigned outputPeak() { return mode == Live ? level.load() : 0; }
int gainDb() { return gain.load(std::memory_order_relaxed); }
void setGainDb(int value) { gain.store(std::clamp(value, -20, 20), std::memory_order_relaxed); }
unsigned sentPackets() { return sent.load(std::memory_order_relaxed); }
bool failed() { return error.exchange(false); }
void stop() {
    mode = Off;
    if (worker.joinable()) worker.join();
    peak = 0;
    level = 0;
    if (const unsigned total = sent.exchange(0))
        brls::Logger::info("Foundation mic: capture stopped after {} datagrams", total);
    foundationMicRequest(false);
}
void select(State next) {
    if (next == Off) { stop(); return; }
    if (!foundationMicReady()) { stop(); return; }
    if (mode == Off) stop();
    if (next == Live && mode != Live) {
        ++interval;
        peak = 0;
        level = 0;
    }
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
