"""Exercise Switch 1 frame binding and presentation with a checked command queue."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method

fixture = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <chrono>
#include <utility>

constexpr int AV_PIX_FMT_NVTEGRA = 99;
struct AVBufferRef { uint8_t* data; };
struct AVNVTegraFrame { AVBufferRef* map_ref; };
struct AVFrame {
    int width = 1920, height = 1080, format = AV_PIX_FMT_NVTEGRA;
    AVBufferRef* buf[1]{};
    uint8_t* data[2]{};
};
struct AVNVTegraMap { uint32_t handle; void* addr; uint32_t size; };
AVNVTegraMap* av_nvtegra_frame_get_fbuf_map(const AVFrame* f) {
    assert(f && f->format == AV_PIX_FMT_NVTEGRA && f->buf[0] && f->buf[0]->data);
    auto* ref = reinterpret_cast<AVNVTegraFrame*>(f->buf[0]->data)->map_ref;
    assert(ref);
    return reinterpret_cast<AVNVTegraMap*>(ref->data);
}
uint32_t av_nvtegra_map_get_handle(AVNVTegraMap* m) {return m->handle;}
void* av_nvtegra_map_get_addr(AVNVTegraMap* m) {return m->addr;}
uint32_t av_nvtegra_map_get_size(AVNVTegraMap* m) {return m->size;}
struct NVGcontext {};
namespace brls {
struct Application {static constexpr int windowWidth = 1920, windowHeight = 1080;};
struct Logger {
    template<class... T> static void error(T...) {}
    template<class... T> static void debug(T...) {}
};
}

static bool allocates = true;
static int creations, frames;
static uint64_t timeCount, nowMs = 1;
uint64_t LiGetMillis() {return nowMs;}
using PostProcessClock = std::chrono::steady_clock;
template<class T> uint64_t toMicroseconds(T) {return 1;}
constexpr int DkMemBlockFlags_CpuUncached=1, DkMemBlockFlags_GpuCached=2, DkMemBlockFlags_Image=4;
namespace dk {
struct MemBlockMaker {
    int dev;
    uint32_t size;
    MemBlockMaker& setFlags(int) {return *this;}
    MemBlockMaker& setStorage(void* p) {assert(p && size);return *this;}
    bool create() {++creations;return allocates;}
};
}
struct Image {
    int value = -1;
    void initialize(int i, bool live, uint32_t) {assert(live);value=i;}
    void initialize(const Image& source) {value=source.value;}
};
struct Binding {
    uint32_t handle, size, chromaOffset;
    void* cpuAddr;
    bool memblock;
    Image luma, chroma, lumaDesc, chromaDesc;
};
struct Ring {
    bool busy = false;
    int begins = 0, ends = 0;
    void begin(int) {assert(!busy);busy=true;++begins;}
    int end(int) {assert(busy);busy=false;++ends;return 1;}
};
struct Queue {
    int bindings = 0, draws = 0, waits = 0;
    void waitIdle() {++waits;}
    void submitCommands(int cmd) {
        if (cmd==1) ++bindings;
        else {assert(cmd==2);++draws;}
    }
};
struct Context {
    int fail = -1, writes = 0, barriers = 0, flushes = 0;
    int unavailable = -1, next = 0, live = 0;
    int allocateImageIndex() {
        const int index = next++;
        if (index == unavailable) return -1;
        live |= 1 << index;
        return index;
    }
    void freeImageIndex(int index) {
        assert(live & (1 << index));
        live &= ~(1 << index);
    }
    bool updateImageDescriptor(int, int slot, const Image& d) {
        assert(slot == d.value);
        ++writes;
        return fail != -2 && slot != fail;
    }
    void invalidateImageDescriptors(int) {++barriers;}
    void queueFlush() {++flushes;}
};
/*STATS*/
struct DKVideoRenderer {
    using FrameMapping = Binding;
    Queue queue;
    Ring updateCmdMemRing;
    Context context;
    Context* vctx = &context;
    int dev = 0, currentMappingIndex = -1, updateCmdbuf = 0, cmdlist = 2;
    int lumaTextureId = -1, chromaTextureId = -1;
    int sourceTextureId = -1, upscalingTextureId = -1, rcasTextureId = -1;
    int lumaMappingLayout = 0, chromaMappingLayout = 1;
    std::vector<FrameMapping> frameMappings;
    bool m_is_initialized=true;
    bool m_upscaling_enabled=false, m_dithering_enabled=false, m_rcas_enabled=false;
    VideoRenderStats m_video_render_stats_progress{}, m_video_render_stats_cache{};
    int presentations = 0;
    void checkAndInitialize(int,int,AVFrame*) {}
    void updateRenderState(int,int,AVFrame*) {}
    bool canPresent = true;
    bool submitUpscalingPresentPass() {if (!canPresent) return false; ++presentations;return true;}
    void submitDirect() {queue.submitCommands(cmdlist);}
    void invalidateHardwareResources();
    bool reserveImageSlots();
    void releaseImageSlots();
    bool submitFrame(NVGcontext*, int, int, AVFrame*, int);
    bool updateFrameMapping(AVFrame*);
};
/*CODE*/

struct Picture {
    uint8_t pixels[256] = {};
    AVNVTegraMap map{3, pixels, sizeof pixels};
    AVBufferRef storage{reinterpret_cast<uint8_t*>(&map)};
    AVNVTegraFrame hardware{&storage};
    AVBufferRef reference{reinterpret_cast<uint8_t*>(&hardware)};
    AVFrame frame{};
    Picture() {
        frame.buf[0] = &reference;
        frame.data[0] = pixels;
        frame.data[1] = pixels+160;
    }
};
int main() {
    constexpr int slots = PATHS == 1 ? 2 : 5;
    for (int i=0; i<slots; ++i) {
        DKVideoRenderer view;
        view.context.unavailable = i;
        assert(!view.reserveImageSlots() && view.context.live == 0);
        view.context.unavailable = -1;
        view.context.next = 0;
        assert(view.reserveImageSlots() && view.context.live == (1 << slots) - 1);
        view.releaseImageSlots();
        assert(view.context.live == 0);
    }
    for (int path = 0; path < PATHS; ++path) {
        DKVideoRenderer view;
        assert(view.reserveImageSlots());
        view.m_rcas_enabled = path == 1;
        view.m_dithering_enabled = path == 2;
        view.m_upscaling_enabled = path == 3;
        Picture a,b;
        b.map.handle = 4;
        int drawsAtReset = 0;
        auto reset = [&] {
            view.invalidateHardwareResources();
            drawsAtReset = view.queue.draws;
            assert(!view.m_video_render_stats_progress.rendered_frames);
            assert(!view.m_video_render_stats_cache.rendered_frames);
        };
        auto show = [&](Picture& p) {
            const int before = view.queue.draws;
            const bool accepted = view.submitFrame(nullptr,1280,720,&p.frame,0);
            assert(accepted == (view.queue.draws > before));
            assert(!view.updateCmdMemRing.busy);
            assert(view.updateCmdMemRing.begins == view.updateCmdMemRing.ends);
            assert(view.queue.bindings == view.updateCmdMemRing.ends);
            assert(view.presentations == (path ? view.queue.draws : 0));
            assert(int(view.m_video_render_stats_progress.rendered_frames) == view.queue.draws - drawsAtReset);
        };
        show(a);
        show(a);
        assert(view.queue.draws == 2 && view.context.writes == 2 && view.context.barriers == 1);
        reset();
        assert(view.frameMappings.empty() && view.currentMappingIndex == -1);
        a.storage.data = nullptr;
        show(a);
        const int withoutMap = view.queue.draws - 2;
        a.storage.data = reinterpret_cast<uint8_t*>(&a.map);
        show(a);
        const int prev = view.queue.draws;
        view.context.fail = 1;
        show(b);
        const int partial = view.queue.draws - prev;
        const int writes = view.context.writes;
        view.context.fail = -1;
        show(a);
        const int rebound = view.context.writes - writes;
        std::printf("path=%d missing_map_draws=%d partial_draws=%d next_plane_updates=%d\n",
                    path,withoutMap,partial,rebound);
        std::fflush(stdout);
        assert(withoutMap == 0 && partial == 0 && rebound == 2);
        assert(view.queue.draws == 4 && view.context.barriers >= 3);
        assert(view.context.flushes == 5);
        view.context.fail = 0;
        show(b);
        assert(view.currentMappingIndex == -1 && view.queue.draws == 4);
        view.context.fail = -1;
        show(b);
        assert(view.queue.draws == 5 && view.context.writes == writes+6);
        view.context.fail = -2;
        show(a);
        assert(view.currentMappingIndex == -1 && view.queue.draws == 5);
        view.context.fail = -1;
        reset();
        allocates = false;
        show(a);
        assert(view.frameMappings.empty() && view.queue.draws == 5);
        allocates = true;
        const int before = creations;
        a.frame.format = 1; show(a); a.frame.format = AV_PIX_FMT_NVTEGRA;
        a.frame.buf[0] = nullptr; show(a); a.frame.buf[0] = &a.reference;
        a.reference.data = nullptr; show(a); a.reference.data = reinterpret_cast<uint8_t*>(&a.hardware);
        a.hardware.map_ref = nullptr; show(a); a.hardware.map_ref = &a.storage;
        a.map.addr = nullptr; show(a); a.map.addr = a.pixels;
        a.map.size = 160; show(a); a.map.size = sizeof a.pixels;
        a.frame.data[1] = a.pixels; show(a); a.frame.data[1] = a.pixels+160;
        a.frame.data[0] = a.pixels+192; show(a); a.frame.data[0] = a.pixels;
        a.frame.width = 0; show(a); a.frame.width = 1920;
        view.cmdlist = 0; show(a); view.cmdlist = 2;
        assert(view.frameMappings.empty() && view.queue.draws == 5 && creations == before);
        show(a);
        assert(view.queue.draws == 6 && view.frameMappings.size() == 1 && creations == before+1);
        for (int i=0; i<60; ++i) show(a);
        assert(view.queue.draws == 66 && creations == before+1);
        if (path) {
            // The intermediate pass is not a draw to the display.
            view.canPresent = false;
            assert(!view.submitFrame(nullptr,1280,720,&a.frame,0));
            assert(view.m_video_render_stats_progress.rendered_frames == 61);
            assert(view.m_video_render_stats_progress.post_processed_frames == 61);
            assert(view.m_video_render_stats_progress.upscaled_frames == (path == 3 ? 61 : 0));
            view.canPresent = true;
            assert(view.submitFrame(nullptr,1280,720,&a.frame,0));
            assert(view.m_video_render_stats_progress.rendered_frames == 62);
        }
        // A complete previous window can be replayed as-is, or a partial
        // measurement can include the entire downtime in the new FPS.
        for (bool partial : {false, true}) {
            reset();
            const auto start = nowMs + 1000;
            for (int i = 0; i <= (partial ? 18 : 12); ++i) {
                nowMs = start + i * 1000 / 60;
                assert(view.submitFrame(nullptr,1280,720,&a.frame,0));
            }
            assert(view.m_video_render_stats_cache.rendered_fps == 60);
            assert(view.m_video_render_stats_progress.rendered_frames == (partial ? 6 : 0));
            nowMs += 10000;
            reset();
            assert(!view.m_video_render_stats_cache.rendered_fps);
            assert(!view.m_video_render_stats_cache.post_processed_frames);
            assert(!view.m_video_render_stats_progress.measurement_start_timestamp);
            const auto resume = nowMs + 500;
            for (int i = 0; i <= 6; ++i) {
                nowMs = resume + i * 1000 / 30;
                assert(view.submitFrame(nullptr,1280,720,&a.frame,0));
                if (i < 6) assert(!view.m_video_render_stats_cache.rendered_frames);
            }
            const auto& stats = view.m_video_render_stats_cache;
            assert(stats.measurement_start_timestamp == resume);
            assert(stats.rendered_frames == 7 && stats.rendered_fps == 30);
            assert(stats.post_processed_frames == (path ? 7 : 0));
        }
        view.releaseImageSlots();
        assert(view.context.live == 0);
    }
}
"""


def main():
    base = ROOT / 'app/src/streaming/video'
    src = (base / 'deko3d/DKVideoRenderer.cpp').read_text()
    stats = method((base / 'IVideoRenderer.hpp').read_text(), 'struct VideoRenderStats {') + ';'
    setup = method(src, 'void DKVideoRenderer::checkAndInitialize(')
    assert setup.index('if (!reserveImageSlots())') < setup.index('pool_code.emplace(')
    code = '\n'.join(method(src, sig + ' DKVideoRenderer::' + name + '(') for sig,name in (
        ('bool','reserveImageSlots'), ('void','releaseImageSlots'),
        ('void','invalidateHardwareResources'), ('bool','updateFrameMapping'), ('bool','submitFrame')))
    unit = fixture.replace('/*STATS*/', stats).replace('/*CODE*/',code)
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'bindings'
        for variant in (['-DPATHS=1'], ['-DSUPPORT_UPSCALING','-DPATHS=4']):
            subprocess.run([os.environ.get('CXX','c++'),'-std=c++17',*sys.argv[1:],
                            '-DPLATFORM_SWITCH',*variant,'-x','c++','-','-o',exe],
                           input=unit,text=True,check=True)
            subprocess.run([exe],check=True)
    print("PASS Deko3D frame bindings and presentation")


if __name__ == '__main__':
    main()
