#pragma once

#include "Singleton.hpp"
#include <array>
#include <chrono>
#include <functional>
#include "Settings.hpp"
#include <mutex>
#include <queue>
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include <optional>
#include "switch/FrameTiming.hpp"
#endif

extern "C" {
#include <libavcodec/avcodec.h>
}

struct FrameCounter {
    uint64_t second = 0;
    size_t presented = 0;
    size_t skipped = 0;
    double latencyMs = -1.0;
};

class AVFrameQueue {
public:
    explicit AVFrameQueue();
    ~AVFrameQueue();

    bool push(AVFrame* item);
    bool pushTransferred(AVFrame* item);
    AVFrame* pop(bool* consumed = nullptr);
    AVFrame* acquireWriteFrame();
    void recycleWriteFrame(AVFrame*& frame);
    void configure(size_t queueLimit, int streamFps, bool transferOwnershipEnabled, size_t capacityLimit = 0);
    static size_t capacityFor(size_t configuredQueueSize);

    [[nodiscard]] size_t size() const;
    [[nodiscard]] size_t targetDepth() const;
    [[nodiscard]] size_t capacity() const;
    [[nodiscard]] size_t getFakeFrameUsage() const;
    [[nodiscard]] size_t getFramesDropStat() const;
    [[nodiscard]] size_t getEmptyQueueStat() const;
    [[nodiscard]] size_t getRebufferHoldStat() const;
    [[nodiscard]] size_t getOverflowDropStat() const;
    [[nodiscard]] size_t getPacingSkipStat() const;
    [[nodiscard]] size_t getScheduledHoldStat() const;
    [[nodiscard]] size_t getMaxPushBurstStat() const;
    [[nodiscard]] size_t getLocalClockPacedFrameStat() const;
    [[nodiscard]] size_t getPlayoutResyncStat() const;
    [[nodiscard]] double getEstimatedSourceFps() const;

    void recordArrival(int64_t pts, std::chrono::steady_clock::time_point arrival);
    [[nodiscard]] FrameCounter frameCounter() const;

    void cleanup();

private:
    friend class AVFrameHolder;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    std::optional<switch_stats::FrameTiming> timing;
    std::optional<switch_stats::PresentedIntervals> presentedIntervals;
    bool awaitingPresentation = false;
    bool confirmPresentation(const AVFrame* frame);
#endif
    AVFrame* acquireFrameLocked();
    bool pushTransferredLocked(AVFrame* item);
    void recordArrivalLocked(std::chrono::steady_clock::time_point now);
    void resetArrivalRateEstimatorLocked();
    void trimToPlayoutWindowLocked();
    void updateFrameCounterLocked(std::chrono::steady_clock::time_point now);
    void countPresentedLocked(const AVFrame* frame, std::chrono::steady_clock::time_point now);

    struct Arrival {
        int64_t pts = 0;
        std::chrono::steady_clock::time_point time{};
    };
    std::array<Arrival, 64> arrivals{};
    size_t nextArrival = 0;
    std::chrono::steady_clock::time_point counterStart{};
    size_t counterPresented = 0;
    size_t counterSkippedBase = 0;
    std::chrono::nanoseconds counterLatency{0};
    size_t counterLatencySamples = 0;
    FrameCounter lastFrameCounter;
    size_t limit = 0;
    std::queue<AVFrame*> queue;
    std::queue<AVFrame*> freeQueue;
    AVFrame* bufferFrame = nullptr;
    bool transferOwnership = false;
    size_t targetBufferedFrames = 0;
    int streamFps = 0;
    std::chrono::nanoseconds adaptiveFrameInterval{0};
    std::chrono::steady_clock::time_point lastDraw{};
    std::chrono::nanoseconds averageDrawInterval{0};
    std::chrono::steady_clock::time_point arrivalWindowStart{};
    std::chrono::steady_clock::time_point lastArrival{};
    size_t arrivalWindowFrames = 0;
    size_t arrivalRateSamples = 0;
    double estimatedSourceFps = 0.0;
    double frameCredit = 0.0;
    bool drawClockStarted = false;
    bool arrivalClockStarted = false;
    bool startupBuffering = true;
    bool playoutResyncNeeded = true;
    mutable std::mutex m_mutex;
    size_t fakeFrameUsedStat = 0;
    size_t framesDroppedStat = 0;
    size_t emptyQueueStat = 0;
    size_t rebufferHoldStat = 0;
    size_t overflowDropStat = 0;
    size_t pacingSkipStat = 0;
    size_t scheduledHoldStat = 0;
    size_t pushesSincePop = 0;
    size_t maxPushBurstStat = 0;
    size_t localClockPacedFrameStat = 0;
    size_t playoutResyncStat = 0;
};

class AVFrameHolder : public Singleton<AVFrameHolder> {
  public:
    void push(AVFrame* frame) {
        m_frame_queue.push(frame);
    }

    void pushTransferred(AVFrame* frame) {
        m_frame_queue.pushTransferred(frame);
    }

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    enum class Presentation { Empty, Rejected, Repaint, NewFrame };

    // Drawing can block on the GPU. Never hold the decoder queue lock here.
    template<class Submit>
    [[nodiscard]] Presentation present(Submit&& submit) {
        auto* frame = m_frame_queue.pop();
        if (!frame) return Presentation::Empty;
        if (!submit(frame)) return Presentation::Rejected;
        return m_frame_queue.confirmPresentation(frame)
            ? Presentation::NewFrame : Presentation::Repaint;
    }
#else
    void get(const std::function<void(AVFrame*)>& fn, bool* consumed = nullptr) {
        auto frame = m_frame_queue.pop(consumed);

        if (frame) {
            fn(frame);
        }
    }
#endif

    AVFrame* acquireWriteFrame() {
        return m_frame_queue.acquireWriteFrame();
    }

    void recycleWriteFrame(AVFrame*& frame) {
        m_frame_queue.recycleWriteFrame(frame);
    }

    void prepare(int streamFps, bool transferOwnership = false, size_t capacityLimit = 0)
    {
        m_frame_queue.configure(Settings::instance().frames_queue_size(), streamFps, transferOwnership, capacityLimit);
    }

    void cleanup() {
        m_frame_queue.cleanup();
    }

    [[nodiscard]] size_t getFakeFrameStat() const { return m_frame_queue.getFakeFrameUsage(); }
    [[nodiscard]] size_t getFrameDropStat() const { return m_frame_queue.getFramesDropStat(); }
    [[nodiscard]] size_t getFrameQueueSize() const { return m_frame_queue.size(); }
    [[nodiscard]] size_t getFrameQueueTargetDepth() const { return m_frame_queue.targetDepth(); }
    [[nodiscard]] size_t getFrameQueueCapacity() const { return m_frame_queue.capacity(); }
    [[nodiscard]] size_t getFrameQueueEmptyStat() const { return m_frame_queue.getEmptyQueueStat(); }
    [[nodiscard]] size_t getFrameQueueRebufferHoldStat() const { return m_frame_queue.getRebufferHoldStat(); }
    [[nodiscard]] size_t getFrameQueueOverflowDropStat() const { return m_frame_queue.getOverflowDropStat(); }
    [[nodiscard]] size_t getFrameQueuePacingSkipStat() const { return m_frame_queue.getPacingSkipStat(); }
    [[nodiscard]] size_t getFrameQueueScheduledHoldStat() const { return m_frame_queue.getScheduledHoldStat(); }
    [[nodiscard]] size_t getFrameQueueMaxPushBurstStat() const { return m_frame_queue.getMaxPushBurstStat(); }
    [[nodiscard]] size_t getFrameQueueLocalClockPacedFrameStat() const { return m_frame_queue.getLocalClockPacedFrameStat(); }
    [[nodiscard]] size_t getFrameQueuePlayoutResyncStat() const { return m_frame_queue.getPlayoutResyncStat(); }
    [[nodiscard]] double getFrameQueueEstimatedSourceFps() const { return m_frame_queue.getEstimatedSourceFps(); }

    void recordArrival(int64_t pts, std::chrono::steady_clock::time_point arrival) {
        m_frame_queue.recordArrival(pts, arrival);
    }
    [[nodiscard]] FrameCounter getFrameCounter() const { return m_frame_queue.frameCounter(); }
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    void collectTiming(bool enabled) {
        std::lock_guard<std::mutex> lock(m_frame_queue.m_mutex);
        if (enabled) m_frame_queue.timing.emplace();
        else m_frame_queue.timing.reset();
    }
    void collectPresented(bool enabled) {
        std::lock_guard<std::mutex> lock(m_frame_queue.m_mutex);
        if (enabled) m_frame_queue.presentedIntervals.emplace();
        else m_frame_queue.presentedIntervals.reset();
    }
    std::optional<double> onePercentLow(std::chrono::steady_clock::time_point now) const {
        // Sort a snapshot off the queue lock and only at HUD refresh time.
        std::optional<switch_stats::PresentedIntervals> snapshot;
        {
            std::lock_guard<std::mutex> lock(m_frame_queue.m_mutex);
            snapshot = m_frame_queue.presentedIntervals;
        }
        if (!snapshot) return {};
        return snapshot->onePercentLow(now);
    }
    void markFeedback() {
        std::lock_guard<std::mutex> lock(m_frame_queue.m_mutex);
        if (m_frame_queue.timing) m_frame_queue.timing->afterReport = true;
    }
    [[nodiscard]] switch_stats::FrameTiming getTiming() const {
        std::lock_guard<std::mutex> lock(m_frame_queue.m_mutex);
        return m_frame_queue.timing.value_or(switch_stats::FrameTiming{});
    }
#endif

  private:
    AVFrameQueue m_frame_queue;
};
