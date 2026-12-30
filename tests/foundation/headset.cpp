// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the real capture worker without a microphone, codec, sockets or SDK.
#include "../../app/src/streaming/switch/Headset.hpp"
#include "../../app/src/foundation/Microphone.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>

namespace brls {
struct Logger {
    template<typename... A> static void info(A...) {}
    static void error(const char*) {}
};
}
using namespace std::chrono_literals;
using u32 = uint32_t;
#define R_FAILED(x) ((x) != 0)
#define R_SUCCEEDED(x) ((x) == 0)
constexpr int PcmFormat_Int16 = 2;
struct AudioInBuffer {
    AudioInBuffer* next;
    void* buffer;
    size_t buffer_size, data_size, data_offset;
};

enum Fault { None, Open, Init, Route, Multiple, Format, Rate, Channels, Append, Bitrate, Start, Send };
static Fault fault;
static bool negotiated, midEncode;
static std::deque<AudioInBuffer*> queued;
static unsigned sockets, devices, encoders, packets, encoded, resets;
static std::mutex lock;
static std::condition_variable wake;
static unsigned waiting, permits;
static int value;

bool foundationMicReady() { return negotiated; }
void foundationMicRequest(bool on) { assert(!on); }
int foundationMicOpen() { if (fault == Open) return -1; ++sockets; return 0; }
void foundationMicClose() { assert(sockets == 1); --sockets; }
int foundationMicSend(const unsigned char* data, int size) {
    if (fault == Send) return -1;
    assert(size == 1 && *data == 1 && headset::state() == headset::Live);
    ++packets;
    return size;
}

int audinInitialize() { if (fault == Init) return -1; ++devices; return 0; }
void audinExit() { assert(devices == 1); queued.clear(); --devices; }
int audinListAudioIns(char* name, int, u32* count) {
    std::strcpy(name, fault == Route ? "Other" : "BuiltInHeadset");
    *count = fault == Multiple ? 2 : 1;
    return 0;
}
int audinGetSampleRate() { return fault == Rate ? 44100 : 48000; }
int audinGetChannelCount() { return fault == Channels ? 1 : 2; }
int audinGetPcmFormat() { return fault == Format ? -1 : PcmFormat_Int16; }
int audinAppendAudioInBuffer(AudioInBuffer* b) {
    if (fault == Append) return -1;
    assert(b->data_size == 3840 && b->buffer_size == 4096);
    assert(reinterpret_cast<uintptr_t>(b->buffer) % 4096 == 0);
    queued.push_back(b);
    return 0;
}
int audinStartAudioIn() { return fault == Start ? -1 : 0; }
void audinStopAudioIn() {}
int audinWaitCaptureFinish(AudioInBuffer** out, u32* count, uint64_t) {
    std::unique_lock<std::mutex> guard(lock);
    assert(queued.size() == 3);
    ++waiting;
    wake.notify_all();
    while (!permits && headset::state() != headset::Off) wake.wait_for(guard, 5ms);
    if (!permits) return -1;
    --permits;
    *out = queued.front();
    queued.pop_front();
    *count = 1;
    std::fill_n(static_cast<int16_t*>((*out)->buffer), 1920, value);
    return 0;
}

constexpr int OPUS_APPLICATION_VOIP = 0, OPUS_RESET_STATE = 1, OPUS_OK = 0;
#define OPUS_SET_BITRATE(rate) rate
int* opus_encoder_create(int rate, int channels, int, int* status) {
    assert(rate == 48000 && channels == 1);
    ++encoders;
    *status = 0;
    return new int;
}
int opus_encoder_ctl(int*, int option) {
    if (option == OPUS_RESET_STATE) ++resets;
    else assert(option == 32000);
    return fault == Bitrate ? -1 : OPUS_OK;
}
int opus_encode(int*, const int16_t* mono, int frames, unsigned char* packet, int) {
    assert(frames == 960 && mono[0] != 42); // 42 represents a muted or stale buffer.
    ++encoded;
    if (midEncode) {
        headset::select(headset::Muted);
        headset::select(headset::Live);
        midEncode = false;
    }
    packet[0] = 1;
    return 1;
}
void opus_encoder_destroy(int* encoder) { --encoders; delete encoder; }

#include "../../app/src/streaming/switch/Headset.cpp"

static void step(int samples, bool fail = false) {
    std::unique_lock<std::mutex> guard(lock);
    assert(wake.wait_for(guard, 2s, [] { return waiting != 0; }));
    const auto last = waiting;
    value = samples;
    ++permits;
    wake.notify_all();
    if (!fail) assert(wake.wait_for(guard, 2s, [=] { return waiting > last; }));
}
static void closed(bool failed) {
    if (failed) {
        const auto end = std::chrono::steady_clock::now() + 2s;
        while (headset::state() != headset::Off && std::chrono::steady_clock::now() < end)
            std::this_thread::yield();
        assert(headset::state() == headset::Off);
    }
    headset::stop();
    assert(headset::failed() == failed && !headset::failed());
    assert(!devices && !sockets && !encoders && !headset::sentPackets());
    assert(queued.empty() && !permits);
    waiting = 0;
}

int main() {
    headset::MicGain limiter;
    for (int db = -20; db <= 20; ++db) {
        // A sweep over every signed 16-bit code, including the asymmetric
        // negative endpoint. Positive gain must not invert or wrap samples.
        for (int v = -32768; v <= 32767; ++v) {
            int16_t input[] = {int16_t(v), 0};
            int out = limiter.process(input, 2, std::abs(v), db);
            assert(std::abs(int(input[0])) == out && input[1] == 0);
            assert((v < 0 && input[0] <= 0) || (v >= 0 && input[0] >= 0));
            if (!db) assert(input[0] == v);
            if (db > 0) assert(out <= 32767);
        }
    }
    assert(!headset::gainDb() && !headset::outputPeak());
    headset::select(headset::Live);
    assert(headset::state() == headset::Off);
    negotiated = true;
    headset::select(headset::Muted);
    assert(!sockets && !devices);
    headset::select(headset::Live);
    step(-32768);
    assert(headset::inputPeak() == 32768);
    assert(packets == 1 && headset::sentPackets() == 1);
    headset::select(headset::Muted);
    for (int i = 0; i < 5; ++i) step(42);
    assert(!headset::inputPeak());
    headset::select(headset::Live);
    for (int i = 0; i < 3; ++i) step(42);
    assert(encoded == 1 && packets == 1);
    step(1234);
    assert(headset::inputPeak() == 1234);
    assert(resets == 1 && packets == 2);
    midEncode = true;
    step(0);
    assert(packets == 2);
    step(42);
    step(42);
    step(0);
    assert(resets == 2 && packets == 3);
    closed(false);

    for (auto f : {Open, Init, Route, Multiple, Format, Rate, Channels, Append, Bitrate, Start, Send}) {
        fault = f;
        headset::select(headset::Live);
        if (f == Send) step(0, true);
        closed(true);
        assert(packets == 3);
    }
    fault = None;
    headset::select(headset::Live);
    step(0);
    closed(false);
    assert(packets == 4);
    headset::setGainDb(100);
    assert(headset::state() == headset::Off && headset::gainDb() == 20);
    headset::select(headset::Live);
    step(1200);
    assert(headset::inputPeak() == 1200 && headset::outputPeak() == 12000);
    step(-32768);
    assert(headset::outputPeak() > 32000 && headset::outputPeak() <= 32767);
    step(1200);
    assert(headset::outputPeak() > 1200 && headset::outputPeak() < 12000);
    headset::setGainDb(-100);
    step(-1400);
    assert(headset::gainDb() == -20 && headset::outputPeak() == 140);
    headset::setGainDb(0);
    step(2100);
    assert(headset::inputPeak() == 2100 && headset::outputPeak() == 2100);
    headset::select(headset::Muted);
    assert(!headset::outputPeak());
    closed(false);
}
