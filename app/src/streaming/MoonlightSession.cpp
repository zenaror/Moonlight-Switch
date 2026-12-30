#include "MoonlightSession.hpp"
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "switch/Headset.hpp"
#include "switch/StreamStart.hpp"
#include "../foundation/FoundationFec.h"
#include "../foundation/Microphone.h"
#endif
#include "AVFrameHolder.hpp"
#include "GameStreamClient.hpp"
#include "InputManager.hpp"
#include "Settings.hpp"
#include "borealis.hpp"
#include <atomic>
#include <string.h>
#ifdef __SWITCH2__
#include "video/Vulkan/Switch2VulkanContext.hpp"
#include "Switch2VideoDecoder.hpp"
#include <switch.h>
#endif

#if defined(PLATFORM_IOS) || defined(PLATFORM_VISIONOS)
extern void getWindowSize(int* w, int* h);
#endif

using namespace brls;

int m_video_format;
static MoonlightSession* m_active_session = nullptr;
static std::atomic<uint64_t> m_session_generation{0};
static MoonlightSessionDecoderAndRenderProvider* m_provider = nullptr;


MoonlightSession* MoonlightSession::activeSession() {
    return m_active_session;
}

void MoonlightSession::requestRestart() {
    // Read only the token on the decoder thread. The session itself belongs
    // to the main thread and may be gone by the time this task is processed.
    const uint64_t generation = m_session_generation.load();
    brls::sync([generation] {
        if (m_active_session && m_active_session->m_generation == generation) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            m_active_session->recover();
#else
            m_active_session->restart();
#endif
        }
    });
}

void MoonlightSession::set_provider(
    MoonlightSessionDecoderAndRenderProvider* provider) {
    m_provider = provider;
}

MoonlightSession::MoonlightSession(const std::string& address, int app_id) {
    m_address = address;
    m_app_id = app_id;
    m_active_session = this;
    m_generation = ++m_session_generation;

    m_video_decoder = m_provider->video_decoder();
    m_video_renderer = m_provider->video_renderer();
    m_audio_renderer = m_provider->audio_renderer();
}

MoonlightSession::~MoonlightSession() {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (m_start) stop(false);
    headset::stop();
#endif
    if (m_video_decoder) {
        delete m_video_decoder;
    }

    if (m_video_renderer) {
        delete m_video_renderer;
    }

    if (m_audio_renderer) {
        delete m_audio_renderer;
    }

#ifdef __SWITCH2__
    if (auto* context = Switch2VulkanContext::current())
        context->setDockedHighRefresh(false);
#endif
    m_active_session = nullptr;
}

// MARK: Connection callbacks

static const char* stages[] = {"STAGE_NONE",
                               "STAGE_PLATFORM_INIT",
                               "STAGE_NAME_RESOLUTION",
                               "STAGE_RTSP_HANDSHAKE",
                               "STAGE_CONTROL_STREAM_INIT",
                               "STAGE_VIDEO_STREAM_INIT",
                               "STAGE_AUDIO_STREAM_INIT",
                               "STAGE_INPUT_STREAM_INIT",
                               "STAGE_CONTROL_STREAM_START",
                               "STAGE_VIDEO_STREAM_START",
                               "STAGE_AUDIO_STREAM_START",
                               "STAGE_INPUT_STREAM_START"};

void MoonlightSession::connection_stage_starting(int stage) {
    brls::Logger::info("MoonlightSession: Starting: {}", stages[stage]);
}

void MoonlightSession::connection_stage_complete(int stage) {
    brls::Logger::info("MoonlightSession: Complete: {}", stages[stage]);
}

void MoonlightSession::connection_stage_failed(int stage, int error_code) {
    brls::Logger::error("MoonlightSession: Failed: {} with error code: {}", stages[stage], error_code);
}

void MoonlightSession::connection_started() {
    brls::Logger::info("MoonlightSession: Connection started");
    if (!m_active_session)
        return;

    MoonlightInputManager::instance().resetControllerState();
    m_active_session->m_stop_requested = false;
    m_active_session->m_is_active = true;
}

void MoonlightSession::connection_terminated(int error_code) {
#if !defined(PLATFORM_SWITCH) || defined(PLATFORM_SWITCH2)
    brls::Logger::info("MoonlightSession: Connection terminated with code: {}", error_code);
#endif
    // Switch joins AsyncTerm (#328). If thread creation fails on Switch 1
    // this can also be a receiver itself. Never stop or join from here.
    const uint64_t generation = m_session_generation.load();
    brls::sync([generation, error_code] {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        brls::Logger::info("MoonlightSession: Connection terminated with code: {}", error_code);
#endif
        if (m_active_session && m_active_session->m_generation == generation)
            m_active_session->handle_connection_terminated(error_code);
    });
}

void MoonlightSession::handle_connection_terminated(int error_code) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    headset::stop();
#endif
    if (m_stop_requested) {
        brls::Logger::info("MoonlightSession: Termination acknowledged after stop request");
        m_is_active = false;
        m_is_terminated = true;
        return;
    }

    // No video packet ever arrived, so a reconnect would only wait again.
    // Usually the PC's firewall is dropping the video port.
    if (error_code == ML_ERROR_NO_VIDEO_TRAFFIC) {
        brls::Logger::info("MoonlightSession: No video traffic from the host");
        m_termination_error = error_code;
        m_is_active = false;
        m_is_terminated = true;
        return;
    }

    if (error_code != 0) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        recover();
#else
        brls::Logger::info("MoonlightSession: Reconnection attempt");
        restart();
#endif
        return;
    }

    m_is_active = false;
    m_is_terminated = true;
}

void MoonlightSession::connection_log_message(const char* format, ...) {
    va_list arglist;
    va_start(arglist, format);
    va_list copy;
    va_copy(copy, arglist);
    const int size = vsnprintf(NULL, 0, format, copy);
    va_end(copy);

    std::string message(size > 0 ? size : 0, ' ');
    if (size > 0)
        vsnprintf(message.data(), message.size() + 1, format, arglist);
    va_end(arglist);

    while (!message.empty() && (message.back() == '\n' || message.back() == '\r'))
        message.pop_back();

    // Pass the text as an argument: library messages may contain { or }.
    brls::Logger::info("{}", message);
}

void MoonlightSession::connection_rumble(unsigned short controller,
                                         unsigned short lowFreqMotor,
                                         unsigned short highFreqMotor) {
    MoonlightInputManager::instance().handleRumble(controller, lowFreqMotor,
                                                   highFreqMotor);
}


void MoonlightSession::connection_rumble_triggers(uint16_t controllerNumber, 
                                                  uint16_t leftTriggerMotor, 
                                                  uint16_t rightTriggerMotor) 
{
    MoonlightInputManager::instance().handleRumbleTriggers(controllerNumber, leftTriggerMotor, rightTriggerMotor);
}

void MoonlightSession::connection_status_update(int connection_status) {
    if (m_active_session) {
        m_active_session->m_connection_status_is_poor =
            connection_status == CONN_STATUS_POOR;
    }
}

void MoonlightSession::connection_set_hdr_mode(bool use_hdr) {
    if (m_active_session) {
        m_active_session->m_use_hdr = use_hdr;
    }
}

// MARK: Video decoder callbacks

int MoonlightSession::video_decoder_setup(int video_format, int width,
                                          int height, int redraw_rate,
                                          void* context, int dr_flags) {
    m_video_format = video_format;
    if (m_active_session) {
        m_active_session->m_stream_format = video_format;
        m_active_session->m_stream_height = height;
        m_active_session->m_stream_fps = redraw_rate;
    }
    if (m_active_session && m_active_session->m_video_decoder) {
        return m_active_session->m_video_decoder->setup(
            video_format, width, height, redraw_rate, context, dr_flags);
    }
    return DR_OK;
}

void MoonlightSession::video_decoder_start() {
    if (m_active_session && m_active_session->m_video_decoder) {
        m_active_session->m_video_decoder->start();
    }
}

void MoonlightSession::video_decoder_stop() {
    if (m_active_session && m_active_session->m_video_decoder) {
        m_active_session->m_video_decoder->stop();
    }
}

void MoonlightSession::video_decoder_cleanup() {
    if (m_active_session && m_active_session->m_video_decoder) {
        m_active_session->m_video_decoder->cleanup();
    }
}

int MoonlightSession::video_decoder_submit_decode_unit(
    PDECODE_UNIT decode_unit) {
    const uint64_t now = LiGetMicroseconds();
    const auto age = std::chrono::microseconds(
        now > decode_unit->receiveTimeUs ? now - decode_unit->receiveTimeUs : 0);
    AVFrameHolder::instance().recordArrival(
        int64_t(decode_unit->presentationTimeUs) * 1000,
        std::chrono::steady_clock::now() - age);

    if (m_active_session && m_active_session->m_video_decoder) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        // Single video producer. Count completed video payloads, excluding
        // audio, FEC and transport headers. Reuse the existing monotonic clock.
        m_active_session->decoderInput.submit(now, decode_unit->fullLength,
                                              decode_unit->frameHostProcessingLatency);
#endif
        return m_active_session->m_video_decoder->submit_decode_unit(
            decode_unit);
    }
    return DR_OK;
}

// MARK: Audio callbacks

int MoonlightSession::audio_renderer_init(
    int audio_configuration, const POPUS_MULTISTREAM_CONFIGURATION opus_config,
    void* context, int ar_flags) {
    if (m_active_session && m_active_session->m_audio_renderer) {
        return m_active_session->m_audio_renderer->init(
            audio_configuration, opus_config, context, ar_flags);
    }
    return DR_OK;
}

void MoonlightSession::audio_renderer_start() {
    if (m_active_session && m_active_session->m_audio_renderer) {
        m_active_session->m_audio_renderer->start();
    }
}

void MoonlightSession::audio_renderer_stop() {
    if (m_active_session && m_active_session->m_audio_renderer) {
        m_active_session->m_audio_renderer->stop();
    }
}

void MoonlightSession::audio_renderer_cleanup() {
    if (m_active_session && m_active_session->m_audio_renderer) {
        m_active_session->m_audio_renderer->cleanup();
    }
}

void MoonlightSession::audio_renderer_decode_and_play_sample(
    char* sample_data, int sample_length) {
    if (m_active_session && m_active_session->m_audio_renderer) {
        m_active_session->m_audio_renderer->decode_and_play_sample(
            sample_data, sample_length);
    }
}

// MARK: MoonlightSession

static void stream_size(int& w, int& h, int resolution = Settings::instance().resolution(),
                        int nativeResolutionScale = Settings::instance().native_resolution_scale()) {
    h = resolution;
    w = h * 16 / 9;
    if (resolution == -1) {
#ifdef __SWITCH2__
        u32 nativeWidth = Application::windowWidth, nativeHeight = Application::windowHeight;
        nwindowGetDimensions(nwindowGetDefault(), &nativeWidth, &nativeHeight);
        w = nativeWidth;
        h = nativeHeight;
#elif defined(PLATFORM_IOS) || defined(PLATFORM_VISIONOS)
        getWindowSize(&w, &h);
#else
        h = Application::windowHeight;
        w = Application::windowWidth;
#endif

        if (nativeResolutionScale != 100 && w > 0 && h > 0) {
            w = (w * nativeResolutionScale + 50) / 100;
            h = (h * nativeResolutionScale + 50) / 100;
        }
    }

    // Prohibit odd values rounding up
    if ((h & 1) == 1) {
        h += 1;
    }

    if ((w & 1) == 1) {
        w += 1;
    }
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void MoonlightSession::applyBitratePreset() {
    if (!initial.height) return;
    // Use the final dimensions after scaling, temporary overrides and dock
    // changes. Keep the rate on this session, never in the global slider.
    initial.kbps = bitratePreset.select({m_config.width, m_config.height, m_config.fps},
        initial.kbps, Settings::instance().auto_adjust_bitrate(),
        initial.mode != foundation::AbrMode::Off);
    m_config.bitrate = initial.kbps;
}
#endif

void MoonlightSession::start(ServerCallback<bool> callback, bool is_sunshine) {
    m_is_sunshine = is_sunshine;
    m_stop_requested = false;
    m_is_terminated = false;
    m_termination_error = 0;
    m_display_size_changed_ms = 0;

    LiInitializeStreamConfiguration(&m_config);

    auto codec = Settings::instance().video_codec();
    m_config.bitrate = Settings::instance().bitrate();
    m_config.fps = Settings::instance().fps();
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (initial.height) {
        stream_size(m_config.width, m_config.height, initial.height, initial.scale);
        m_config.fps = initial.fps;
        codec = initial.hevc ? H265 : H264;
    } else {
        stream_size(m_config.width, m_config.height);
    }
    if (profileHeight) {
        m_config.width = profileHeight * 16 / 9;
        m_config.height = profileHeight;
    }
    if (profileFps) m_config.fps = profileFps;
    applyBitratePreset();
    foundationFecRequest(m_automatic_fec);
    decoderInput.reset();
#else
    stream_size(m_config.width, m_config.height);
#endif
#ifdef __SWITCH2__
    if (auto* context = Switch2VulkanContext::current())
        context->setDockedHighRefresh(m_config.fps >= 120 && m_config.height <= 1440);
    m_config.colorSpace = COLORSPACE_REC_709;
    m_config.colorRange = COLOR_RANGE_LIMITED;
#endif
    m_config.audioConfiguration = AUDIO_CONFIGURATION_STEREO;
    m_config.packetSize = 1392;
    m_config.streamingRemotely = STREAM_CFG_AUTO;
    m_config.encryptionFlags = m_is_sunshine ? ENCFLG_ALL : ENCFLG_VIDEO;

    switch (codec) {
    case H264:
        m_config.supportedVideoFormats = VIDEO_FORMAT_H264;
        break;
    case H265:
        m_config.supportedVideoFormats = VIDEO_FORMAT_H265;
            if (Settings::instance().request_hdr())
                m_config.supportedVideoFormats |= VIDEO_FORMAT_H265_MAIN10;
        break;
    case AV1:
        m_config.supportedVideoFormats = VIDEO_FORMAT_AV1_MAIN8;
            if (Settings::instance().request_hdr())
                m_config.supportedVideoFormats |= VIDEO_FORMAT_AV1_MAIN10;
        break;
    default:
        break;
    }

#ifdef __SWITCH2__
    m_config.supportedVideoFormats &=
        Switch2VideoDecoder::hardwareFormats() | Switch2VideoDecoder::softwareFormats();
    if (!m_config.supportedVideoFormats) {
        brls::Logger::warning("No decoder for the selected codec, using H.264");
        m_config.supportedVideoFormats = VIDEO_FORMAT_H264;
    }
#endif

    LiInitializeConnectionCallbacks(&m_connection_callbacks);
    m_connection_callbacks.stageStarting = connection_stage_starting;
    m_connection_callbacks.stageComplete = connection_stage_complete;
    m_connection_callbacks.stageFailed = connection_stage_failed;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // Publish the new session on the UI thread after LiStartConnection returns.
    m_connection_callbacks.connectionStarted = [] {};
#else
    m_connection_callbacks.connectionStarted = connection_started;
#endif
    m_connection_callbacks.connectionTerminated = connection_terminated;
    m_connection_callbacks.logMessage = connection_log_message;
    m_connection_callbacks.rumble = connection_rumble;
    m_connection_callbacks.rumbleTriggers = connection_rumble_triggers;
    m_connection_callbacks.connectionStatusUpdate = connection_status_update;
    m_connection_callbacks.setHdrMode = connection_set_hdr_mode;

    LiInitializeVideoCallbacks(&m_video_callbacks);
    m_video_callbacks.setup = video_decoder_setup;
    m_video_callbacks.start = video_decoder_start;
    m_video_callbacks.stop = video_decoder_stop;
    m_video_callbacks.cleanup = video_decoder_cleanup;
    m_video_callbacks.submitDecodeUnit = video_decoder_submit_decode_unit;

    if (m_video_decoder) {
        m_video_callbacks.capabilities = m_video_decoder->capabilities();
    }

    LiInitializeAudioCallbacks(&m_audio_callbacks);
    m_audio_callbacks.init = audio_renderer_init;
    m_audio_callbacks.start = audio_renderer_start;
    m_audio_callbacks.stop = audio_renderer_stop;
    m_audio_callbacks.cleanup = audio_renderer_cleanup;
    m_audio_callbacks.decodeAndPlaySample =
        audio_renderer_decode_and_play_sample;

    if (m_audio_renderer) {
        m_audio_callbacks.capabilities = m_audio_renderer->capabilities();
    }

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    auto launch = m_start = std::make_shared<StreamStart>();
    auto finish = [this, launch, callback](GSResult<bool> result) {
        // Always release the view's pending callback on the main thread.
        // A cancelled attempt may outlive even the session object.
        if (launch->cancelled()) {
            callback(GSResult<bool>::failure("", GS_CANCELLED));
            return;
        }
        m_start.reset();
        // The receive threads start before LiStartConnection returns. A
        // terminal event already handled on the UI owns the exit reason.
        if (m_is_terminated) {
            callback(GSResult<bool>::failure("", GS_CANCELLED));
            return;
        }
        if (result.isSuccess()) connection_started();
        callback(result);
    };
    GameStreamClient::instance().start(
        m_address, m_config, m_app_id, [this, launch, finish](auto result) {
            if (launch->cancelled() || !result.isSuccess()) {
                finish(GSResult<bool>::failure(result.error(), result.code()));
                return;
            }
            auto server = GameStreamClient::instance().streamServer(m_address);
            if (!server) {
                finish(GSResult<bool>::failure("error/stream_start"_i18n));
                return;
            }
            m_config = result.value();
            brls::async([this, server, launch, finish] {
                const int rc = launch->run([&] {
                    return LiStartConnection(&server->serverInfo, &m_config,
                        &m_connection_callbacks, &m_video_callbacks, &m_audio_callbacks,
                        nullptr, 0, nullptr, 0);
                });
                // common-c already unwinds the completed stages on failure.
                brls::sync([finish, rc] {
                    finish(rc == 0 ? GSResult<bool>::success(true)
                                   : GSResult<bool>::failure("error/stream_start"_i18n));
                });
            });
        }, [launch] { return launch->cancelled(); });
#else
    GameStreamClient::instance().start(
        m_address, m_config, m_app_id, [this, callback](auto result) {
            if (result.isSuccess()) {
                m_config = result.value();
                brls::async([this, callback]() mutable {
                    auto m_data =
                        GameStreamClient::instance().server_data(m_address);

                    int result = LiStartConnection(
                        &m_data.serverInfo, &m_config, &m_connection_callbacks,
                        &m_video_callbacks, &m_audio_callbacks, NULL, 0, NULL, 0);

                    if (result != 0) {
                        LiStopConnection();
                        callback(
                            GSResult<bool>::failure("error/stream_start"_i18n));
                    } else {
                        callback(GSResult<bool>::success(true));
                    }
                });
            } else {
                brls::Logger::error(
                    "MoonlightSession: Failed to start stream: {}",
                    result.error().c_str());
                callback(GSResult<bool>::failure(result.error()));
            }
        });
#endif
}

void MoonlightSession::stop(int terminate_app) {
    if (m_stop_requested.exchange(true))
        return;

    m_is_active = false;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (m_start) m_start->cancel(LiInterruptConnection);
    headset::stop();
#endif
    if (terminate_app) {
        GameStreamClient::instance().quit(m_address, [](auto _) {});
    }

    if (!m_suspended && m_video_renderer)
        m_video_renderer->invalidateHardwareResources();
    LiStopConnection();
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void MoonlightSession::recover() {
    if (m_stop_requested || m_is_terminated) return;
    if (m_suspended) {
        m_restart_pending = true;
        return;
    }

    // A successful handshake can still be followed by another decoder or
    // transport failure before playback resumes. Don't loop on /resume.
    constexpr int maxAttempts = 3;
    if (m_auto_restarts >= maxAttempts) {
        brls::Logger::info("MoonlightSession: giving up after repeated playback failures");
        m_reconnect_error = GS_FAILED;
        m_is_terminated = true;
        stop(false);
        return;
    }
    ++m_auto_restarts;
    brls::Logger::info("MoonlightSession: recovery attempt {}/{}", m_auto_restarts, maxAttempts);
    restart();
}
#endif

void MoonlightSession::restart() {
    // Queued from the decoder thread with brls::sync; the user may have
    // stopped the stream before it ran. Don't bring it back.
    if (m_stop_requested || m_is_terminated)
        return;

    // Borealis can keep processing queued tasks while the console sleeps.
    // Leave decoder/GPU teardown until the render thread is back in focus.
    if (m_suspended) {
        m_restart_pending = true;
        return;
    }

    m_restart_pending = false;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (m_start) m_start->cancel(LiInterruptConnection);
    headset::stop();
#endif
    m_is_active = false;
    if (m_video_renderer)
        m_video_renderer->invalidateHardwareResources();
    m_invalidate_renderer_pending = false;
    LiStopConnection();
    m_generation = ++m_session_generation;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // common-c resets to OK and only reports transitions. After the old
    // workers have stopped, discard their warning and the sampled counters
    // before the UI or ABR can observe the replacement connection.
    m_connection_status_is_poor = false;
    m_recovery_frames = 0;
    m_rejected_draws = {};
    m_session_stats = {};
    m_last_stats_update_ms = 0;
    m_reconnect_error = GS_OK;
    if (prepareMic) {
        prepareMic = false;
        foundationMicRequest(true);
    }
#endif
    auto onRestart = [generation = m_generation](const GSResult<bool>& result) {
        brls::sync([generation, result] {
            if (!m_active_session || m_active_session->m_generation != generation ||
                m_active_session->m_stop_requested)
                return;
            if (result.isSuccess()) {
                brls::Logger::info("MoonlightSession: Reconnected");
            } else {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                // The UI reports only the current attempt, on its next focused
                // draw. Never retain or display arbitrary server response text.
                if (m_active_session->m_is_terminated) return;
                if (result.code() != GS_CANCELLED)
                    m_active_session->m_reconnect_error = result.code();
#endif
                brls::Logger::info("MoonlightSession: Reconnection failed");
                m_active_session->m_is_active = false;
                m_active_session->m_is_terminated = true;
            }
        });
    };
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (changingProfile) {
        changingProfile = false;
        const auto host = GameStreamClient::instance().server_data(m_address);
        if (host.foundationCandidate && host.displaySupport) {
            // Foundation prepares the display on /resume only when no other
            // stream is active. Give its 500 ms RTSP cleanup loop one pass
            // after disconnect. Never sleep the render thread.
            brls::delay(550, [generation = m_generation, onRestart] {
                auto* session = m_active_session;
                if (!session || session->m_generation != generation ||
                    session->m_stop_requested || session->m_is_terminated) return;
                if (session->m_suspended) {
                    session->m_restart_pending = true;
                    return;
                }
                session->start(onRestart, session->m_is_sunshine);
            });
            return;
        }
    }
#endif
    start(onRestart, m_is_sunshine);
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void MoonlightSession::reconnectFec(bool automatic) {
    if (!m_is_active || m_suspended || m_stop_requested || m_is_terminated ||
        !foundationFecActive() || m_automatic_fec == automatic) return;
    m_automatic_fec = automatic;
    restartForChange();
}

bool MoonlightSession::canRestoreProfile() const {
    if (!hasProfileOverride()) return false;
    // Match start(): a profile selected with ZR takes precedence over global settings.
    const auto& settings = Settings::instance();
    const int height = initial.height ? initial.height : settings.resolution();
    const int fps = initial.height ? initial.fps : settings.fps();
    const int scale = initial.height ? initial.scale : settings.native_resolution_scale();
    return fps > 0 && fps <= 60 &&
           (height == -1 ? scale > 0 && scale <= 100 : height > 0 && height <= 1080);
}

void MoonlightSession::reconnectProfile(int height, int fps) {
    if (!m_is_active || m_suspended || m_stop_requested || m_is_terminated) return;
    if (height && height != 720 && height != 1080) return;
    if (fps && fps != 30 && fps != 60) return;
    if (!height && !fps) {
        if (!canRestoreProfile()) return;
        profileHeight = profileFps = 0;
    }
    if (height) profileHeight = height;
    if (fps) profileFps = fps;
    changingProfile = true;
    restartForChange();
}
#endif

void MoonlightSession::follow_display_size() {
    int resolution = Settings::instance().resolution();
    int scale = Settings::instance().native_resolution_scale();
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // Follow Native again when the temporary session profile is cleared.
    if (profileHeight) return;
    if (initial.height) {
        resolution = initial.height;
        scale = initial.scale;
    }
#endif
    // With the Native resolution the stream follows the display, so docking
    // or undocking reconnects at the new size once it has settled.
    if (resolution != -1)
        return;

    int width, height;
    stream_size(width, height, resolution, scale);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // The window can briefly be unavailable during a display transition.
    // Only restart after the same usable size has lasted a full second.
    if (width <= 0 || height <= 0 || width > 1920 || height > 1080) {
        m_display_size_changed_ms = 0;
        return;
    }
    if (pendingWidth != width || pendingHeight != height) {
        pendingWidth = width;
        pendingHeight = height;
        m_display_size_changed_ms = 0;
    }
#endif
    if (width == m_config.width && height == m_config.height) {
        m_display_size_changed_ms = 0;
        return;
    }

    const uint64_t now = LiGetMillis();
    if (m_display_size_changed_ms == 0)
        m_display_size_changed_ms = now;
    if (now - m_display_size_changed_ms < 1000)
        return;

    brls::Logger::info("MoonlightSession: display changed from {}x{} to {}x{}, reconnecting",
                       m_config.width, m_config.height, width, height);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    changingProfile = true;
    restartForChange();
#else
    restart();
#endif
}

void MoonlightSession::set_suspended(bool suspended) {
    if (m_suspended == suspended)
        return;

    m_suspended = suspended;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    m_rejected_draws = {};
    if (m_video_decoder) m_video_decoder->set_output_suspended(suspended);
    if (suspended) {
        headset::stop();
        m_auto_restarts = 0;
        // A short loss of focus can end before the next HUD refresh.
        m_session_stats.video_render_stats = {};
        m_last_stats_update_ms = 0;
    }
#endif
    brls::Logger::info("MoonlightSession: rendering {}",
                       suspended ? "suspended" : "resumed");

    // The renderer belongs to the decoder callbacks, so let draw() reset it
    // on the render thread instead of reaching for it from here.
    if (!suspended)
        m_invalidate_renderer_pending = true;
}

void MoonlightSession::draw(NVGcontext* vg, int width, int height) {
    // Off screen nothing we draw is shown, and during a sleep the graphics
    // service may be going away underneath us.
    if (m_suspended)
        return;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (headset::failed()) brls::Application::notify("settings/mic_failed"_i18n);
#endif
    if (m_restart_pending)
        restart();

    if (!m_is_active)
        return;

#ifdef PLATFORM_SWITCH
    follow_display_size();
#if !defined(PLATFORM_SWITCH2)
    if (!m_is_active) return;
#endif
#endif

    if (m_video_decoder && m_video_renderer) {
        if (m_invalidate_renderer_pending) {
            m_invalidate_renderer_pending = false;
            m_video_renderer->invalidateHardwareResources();
        }

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        using Presentation = AVFrameHolder::Presentation;
        const auto result = AVFrameHolder::instance().present(
            [this, vg, width, height](AVFrame* frame) {
                return m_video_renderer->submitFrame(vg, width, height, frame, m_video_format);
            });
        const uint64_t now = LiGetMillis();
        // Only a stream of actual rejections belongs to the renderer.
        // The receiver and decoder handle empty queues. A keyframe won't
        // repair a failed local draw, so only use the timeout here.
        if (result == Presentation::Rejected && brls::Application::windowWidth > 0 &&
            brls::Application::windowHeight > 0 && foundationFecActive()) {
            if (foundationPollVideo(&m_rejected_draws, now, 0, 10000) == FOUNDATION_VIDEO_TIMEOUT) {
                recover();
                return;
            }
        } else {
            m_rejected_draws.initialized = false;
        }
        // Count a nominal second of successfully submitted new frames on
        // one connection. A repaint or a skipped draw cannot restore retries.
        if (m_auto_restarts && result == Presentation::NewFrame &&
            ++m_recovery_frames >= (m_stream_fps > 0 ? m_stream_fps : 60))
            m_auto_restarts = 0;
#else
        bool consumed = false;
        AVFrameHolder::instance().get(
            [this, vg, width, height](AVFrame* frame) {
                m_video_renderer->draw(vg, width, height, frame, m_video_format);
            }, &consumed);
#ifdef __SWITCH2__
        if (auto* context = Switch2VulkanContext::current())
            context->videoFrameChanged(consumed);
#endif
        const uint64_t now = LiGetMillis();
#endif
        if (m_last_stats_update_ms == 0 || now - m_last_stats_update_ms >= 250) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            // This tick runs independently of the HUD, including on repaints.
            if (brls::Application::windowWidth > 0 && brls::Application::windowHeight > 0)
                m_video_decoder->note_render_tick(now);
#endif
            m_session_stats.video_decode_stats =
                *m_video_decoder->video_decode_stats();
            m_session_stats.video_render_stats =
                *m_video_renderer->video_render_stats();
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            if (result == Presentation::Rejected || result == Presentation::Empty)
                m_session_stats.video_render_stats = {};
#endif
            m_last_stats_update_ms = now;
        }
    }
}
