"""Run the patched Switch 1 vertex upload and frame lifetime against a checked pool."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method

prefix = r"""
#include <cassert>
#include <cstdint>
#include <cstring>
#include <optional>

struct NVGvertex { float x, y, u, v; };
struct DKNVGcontext { int ncalls, npaths, nuniforms, nverts; NVGvertex *verts; };
struct DkRenderer {
    struct Ring {
        bool busy{};
        int starts{}, ends{};
        void begin(int) { assert(!busy); busy = true; ++starts; }
        int end(int) { assert(busy); busy = false; return ++ends; }
    } m_dyn_cmd_mem;
    struct Queue {
        int submissions{};
        void submitCommands(int n) { assert(n == submissions + 1); ++submissions; }
    } m_queue;
    struct Pool {
        struct Handle {
            Pool* pool{};
            bool operator!() const { return !pool; }
            uint32_t getSize() const { assert(pool && pool->live); return pool->size; }
            void* getCpuAddr() {
                assert(pool && pool->live && pool->ring.busy);
                return pool->bytes;
            }
            void* getGpuAddr() { return getCpuAddr(); }
            void destroy() {
                assert(pool && pool->live && pool->ring.busy);
                pool->live = false;
            }
        };
        Ring& ring;
        unsigned char bytes[128]{};
        uint32_t size{};
        int attempts{};
        bool fail{}, live{};
        Handle allocate(uint32_t n) {
            assert(ring.busy && !live && n <= sizeof(bytes));
            ++attempts;
            if (!n || fail) return {};
            live = true;
            size = n;
            return {this};
        }
    } m_data_mem_pool{m_dyn_cmd_mem};
    int m_dyn_cmd_buf{}, draws{};
    std::optional<Pool::Handle> m_vertex_buffer;
    void bind(const DKNVGcontext& ctx, void* addr, uint32_t size) {
        assert(m_dyn_cmd_mem.busy && ctx.ncalls > 0 && ctx.nverts > 0 && ctx.verts);
        assert(size >= ctx.nverts * sizeof(NVGvertex));
        assert(std::memcmp(ctx.verts, addr, ctx.nverts * sizeof(NVGvertex)) == 0);
        ++draws;
    }
    void UpdateVertexBuffer(const void*, size_t);
    void Flush(DKNVGcontext&);
};
"""

cases = r"""
int main() {
    DkRenderer d;
    NVGvertex v[6]{{1, 2, 3, 4}};
    auto& pool = d.m_data_mem_pool;
    auto frame = [&](int calls, int n, NVGvertex* data, int submissions, int draws, int attempts) {
        DKNVGcontext ctx{calls, 1, 1, n, data};
        d.Flush(ctx);
        assert(!ctx.ncalls && !ctx.npaths && !ctx.nuniforms && !ctx.nverts);
        assert(!d.m_dyn_cmd_mem.busy && d.m_dyn_cmd_mem.starts == submissions);
        assert(d.m_dyn_cmd_mem.ends == submissions && d.m_queue.submissions == submissions);
        assert(d.draws == draws && pool.attempts == attempts);
        assert(pool.live == d.m_vertex_buffer.has_value());
    };
    frame(1, 0, nullptr, 0, 0, 0); // Empty text on the first frame.
    frame(1, 3, v,       1, 1, 1);
    frame(0, 3, v,       1, 1, 1);
    frame(1, 0, v,       1, 1, 1); // A retained buffer cannot make empty text drawable.
    frame(1, 3, nullptr, 1, 1, 1);
    v[0].x = 7;
    frame(1, 3, v,       2, 2, 1);
    pool.fail = true;
    frame(1, 6, v,       3, 2, 2); // Failed growth only completes the fence.
    frame(1, 3, v,       4, 2, 3); // Failure with no existing buffer.
    pool.fail = false;
    frame(1, 6, v,       5, 3, 4);
    v[0].x = 8;
    frame(1, 3, v,       6, 4, 4);
}
"""


def fixture(folder):
    renderer = folder / "dk_renderer.cpp"
    shutil.copyfile(ROOT / "extern/borealis/library/lib/extern/nanovg/deko3d" / renderer.name, renderer)
    subprocess.run(["patch", "-s", "--batch", "--fuzz=0", "-p1", "-i",
                    ROOT / "app/src/switch/deko3d.patch"], cwd=folder, check=True)
    source = renderer.read_text()
    flush = method(source, "void DkRenderer::Flush(")
    # Replace only the GPU drawing commands. Keep the original guard and binding arguments.
    first = flush.index("/* Enable blending. */")
    last = flush.index("\n        }", first)
    bind = next(line for line in flush.splitlines() if ".bindVtxBuffer(" in line)
    flush = flush[:first] + bind.strip().replace("m_dyn_cmd_buf.bindVtxBuffer(0,", "bind(ctx,") + flush[last:]
    return "\n".join((prefix, method(source, "void DkRenderer::UpdateVertexBuffer("), flush, cases))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        exe = folder / "vertices"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:],
                        "-D_GLIBCXX_DEBUG", "-x", "c++", "-", "-o", exe],
                       input=fixture(folder), text=True, check=True)
        subprocess.run([exe], check=True, timeout=8)
        print("PASS Switch 1 empty vertex batches and allocation recovery")
