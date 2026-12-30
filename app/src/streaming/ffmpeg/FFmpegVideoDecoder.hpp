#pragma once

#if defined(PLATFORM_ANDROID)
#include <vector>
#endif
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include <mutex>
#include "../../foundation/VideoProgress.h"
#endif

#include "IFFmpegVideoDecoder.hpp"
#include "AVFrameHolder.hpp"
#include "FFmpegVideoDecoderPlatformHelpers.hpp"
#include "FFmpegVideoDecoderLinuxHelpers.hpp"

class FFmpegVideoDecoder : public IFFmpegVideoDecoder {
  public:
    FFmpegVideoDecoder();
    ~FFmpegVideoDecoder();

    int setup(int video_format, int width, int height, int redraw_rate,
              void* context, int dr_flags) override;
    void cleanup() override;
    int submit_decode_unit(PDECODE_UNIT decode_unit) override;
    int capabilities() const override;
    VideoDecodeStats* video_decode_stats() override;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    void set_output_suspended(bool suspended) override {
        std::lock_guard<std::mutex> lock(m_stats_mutex);
        m_output_state = suspended ? OutputState::Paused : OutputState::Resume;
        m_render_first_ms = m_render_last_ms = 0;
    }
    void note_render_tick(uint64_t nowMs) override {
        std::lock_guard<std::mutex> lock(m_stats_mutex);
        if (m_output_state == OutputState::Paused) return;
        if (!m_render_last_ms || nowMs < m_render_last_ms ||
            nowMs - m_render_last_ms > FOUNDATION_VIDEO_POLL_GAP_MS)
            m_render_first_ms = nowMs;
        m_render_last_ms = nowMs;
    }
#endif

  private:
    int decode(char* indata, int inlen);
    int drain_frames();
    int get_frame(bool native_frame, AVFrame** frame);
    int configure_decoder_context(bool enable_hw_decode, bool enable_low_delay,
                                  bool enable_decoder_threads);
    int open_decoder();
    int finalize_decoder_setup();
  #if defined(__linux__) && defined(PLATFORM_DESKTOP)
    void mark_linux_hardware_failure(const char* operation, int error);
  #endif
  #if defined(PLATFORM_ANDROID)
    bool should_delay_android_h264_open() const;
    int prepare_android_h264_extradata(PDECODE_UNIT decode_unit);
  #endif

    AVPacket* m_packet;
    AVBufferRef *hw_device_ctx = nullptr;
    const AVCodec* m_decoder = nullptr;
    AVCodecContext* m_decoder_context = nullptr;
    AVFrame *tmp_frame = nullptr;
    AVFrame** m_frames = nullptr;
    int m_frames_size = 0;

    int m_stream_fps = 0;
    int m_video_format = 0;
    int m_video_width = 0;
    int m_video_height = 0;
    int m_perf_level = 0;
    int m_decoder_threads_setting = 1;
    int m_frames_in = 0;
    int m_frames_out = 0;
    int m_current_frame = 0, m_next_frame = 0;
    uint32_t m_last_frame = 0;
    AVCodecID m_codec_id = AV_CODEC_ID_NONE;

    bool m_hw_decode_active = false;
    bool m_using_android_mediacodec_decoder = false;
    bool m_supports_slice_threading = false;
    bool m_use_decoder_threads = false;
    bool m_use_low_delay = false;
    bool m_decoder_ready = false;
    bool m_decoder_finalized = false;
  #if defined(PLATFORM_ANDROID)
    bool m_defer_android_h264_open = false;
  #endif

    VideoDecodeStats m_video_decode_stats_progress = {};
    VideoDecodeStats m_video_decode_stats_cache = {};
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // Decode owns the two working buffers above. Only complete windows are
    // shared with the render thread, which owns the returned readout.
    std::mutex m_stats_mutex;
    VideoDecodeStats m_published_stats = {};
    VideoDecodeStats m_stats_readout = {};
    // Focus changes are delivered on the UI thread. Keep both edges even
    // when no decode unit arrived while the application was in the background.
    enum class OutputState { Active, Paused, Resume };
    OutputState m_output_state = OutputState::Active; // protected by m_stats_mutex
    // Bounds of the current uninterrupted series of render ticks. Protected
    // by m_stats_mutex. A tick alone never initiates a reconnect.
    uint64_t m_render_first_ms = 0, m_render_last_ms = 0;
    // Owned exclusively by the decoder thread between setup and cleanup.
    FoundationVideoProgress m_output_progress = {};
    FoundationVideoAction poll_output() {
        std::lock_guard<std::mutex> lock(m_stats_mutex);
        if (m_output_state == OutputState::Paused) return FOUNDATION_VIDEO_WAIT;
        if (m_output_state == OutputState::Resume) {
            m_output_progress.initialized = false;
            m_output_state = OutputState::Active;
        }
        // The receiver can see progress on its next poll even when consecutive
        // decoder calls straddle the ten-second deadline. Only count a longer
        // gap if the render loop kept running across it. A focus transition,
        // stale tick or scheduler pause must not cause a spurious reconnect.
        constexpr unsigned timeoutMs = 10000;
        const uint64_t now = LiGetMillis();
        const bool covered = m_render_last_ms && m_render_first_ms <= m_output_progress.lastPollMs &&
            m_render_last_ms <= now && now - m_render_last_ms <= FOUNDATION_VIDEO_POLL_GAP_MS;
        return foundationPollVideoWithGap(&m_output_progress, now, 0, timeoutMs,
                                          covered ? UINT64_MAX : timeoutMs);
    }
#endif
    uint64_t m_stats_window_start = 0;
    int m_consecutive_decode_errors = 0;
    bool m_reconnect_requested = false;
    size_t m_ffmpeg_buffer_capacity = 0;

    char* m_ffmpeg_buffer = nullptr;
  #if defined(PLATFORM_ANDROID)
    std::vector<uint8_t> m_pending_extradata;
  #endif
    bool m_use_zero_copy_holder = false;
#if defined(PLATFORM_ANDROID)
    ffmpeg::decoder::AndroidMediaCodecState m_android_mediacodec;
#endif
#if defined(__linux__) && defined(PLATFORM_DESKTOP)
    ffmpeg::decoder::LinuxHardwareState m_linux_hardware;
    bool m_linux_hardware_failed = false;
#endif
#if defined(_WIN32) && defined(USE_D3D11_RENDERER)
  ffmpeg::decoder::D3D11State m_d3d11;
#endif
};
