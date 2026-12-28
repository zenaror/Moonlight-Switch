"""Run the patched Borealis accessors against a bounded mock lbl service."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


root = Path(__file__).resolve().parents[2]
platform = root / "extern/borealis/library/lib/platforms/switch"
patch = root / "app/src/switch/backlight.patch"
with tempfile.TemporaryDirectory() as directory:
    run = Path(directory)
    for name in ("switch_platform.cpp", "switch_wrapper.c"):
        shutil.copyfile(platform / name, run / name)
    subprocess.run(["patch", "-s", "--batch", "--fuzz=0", "-p1", "-i", patch],
                   cwd=run, check=True)
    wrapper = (run / "switch_wrapper.c").read_text()
    assert "lblInitialize(" not in wrapper and "lblExit(" not in wrapper
    code = (run / "switch_platform.cpp").read_text()
    assert "appletSetMediaPlaybackState(disable)" in code
    functions = code[code.index("void SwitchPlatform::setBacklightBrightness"):
                     code.index("bool SwitchPlatform::canSetBacklightBrightness")]
    test = r"""
#include <cassert>
struct SwitchPlatform {
    void setBacklightBrightness(float);
    float getBacklightBrightness();
};
#define R_FAILED(result) ((result) != 0)
static bool held, unavailable;
static float value = 0.5f;
int lblInitialize() {
    assert(!held);
    if (unavailable) return 1;
    held = true;
    return 0;
}
void lblExit() { assert(held); held = false; }
void lblSetCurrentBrightnessSetting(float v) { assert(held); value = v; }
void lblGetCurrentBrightnessSetting(float* v) { assert(held); *v = value; }
""" + functions + r"""
int main() {
    SwitchPlatform p;
    assert(p.getBacklightBrightness() == 0.5f && !held);
    unavailable = true;
    p.setBacklightBrightness(0.1f);
    assert(p.getBacklightBrightness() == 0 && !held && value == 0.5f);
    unavailable = false;
    p.setBacklightBrightness(1.2f);
    assert(p.getBacklightBrightness() == 1 && !held);
    p.setBacklightBrightness(-0.2f);
    assert(p.getBacklightBrightness() == 0 && !held);
}
"""
    subprocess.run([os.environ.get("CXX", "g++"), "-x", "c++", "-std=c++17",
                    *sys.argv[1:], "-", "-o", run / "test"], text=True, input=test, check=True)
    subprocess.run([run / "test"], check=True)
print("PASS backlight")
