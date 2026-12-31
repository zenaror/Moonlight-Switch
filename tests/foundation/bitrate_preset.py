#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the Switch bitrate controls against local settings and the Borealis event queue."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
from test_stream_lifecycle import ROOT, method

fixture = r"""
#include "switch/BitratePreset.hpp"
#include <borealis/core/event.hpp>
#include <jansson.h>
#include <array>
#include <cassert>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace brls {
using VoidEvent = Event<>;
struct Application {
    static inline int windowWidth=1280, windowHeight=720;
    static VoidEvent* getWindowSizeChangedEvent() { static VoidEvent event; return &event; }
    static void resize(int width, int height) {
        windowWidth=width; windowHeight=height;
        getWindowSizeChangedEvent()->fire();
    }
};
struct View {};
struct BooleanCell : View {
    bool on;
    std::function<void(bool)> select;
    void init(std::string name, bool value, std::function<void(bool)> cb) {
        assert(name=="settings/auto_adjust_bitrate");
        on=value;
        select=cb;
    }
};
struct Selector {
    Event<int> event;
    Event<int>* getEvent() { return &event; }
    Selector* operator->() { return this; }
};
struct Header : View {
    std::string label;
    void setSubtitle(std::string s) { label=std::move(s); }
    Header* operator->() { return this; }
};
struct Box {
    std::vector<View*> items;
    const auto& getChildren() { return items; }
    void addView(View* v, size_t i) { assert(i==2); items.insert(items.begin()+i,v); }
};
struct Slider : View {
    Box* parent;
    float position;
    Event<float> event;
    Slider* operator->() { return this; }
    View* getView() { return this; }
    Box* getParent() { return parent; }
    Event<float>* getProgressEvent() { return &event; }
    void setProgress(float value) { position=std::clamp(value,0.f,1.f); event.fire(position); }
};
}
using namespace brls;
std::string operator""_i18n(const char* s, size_t) { return s; }
struct Settings {
    static Settings& instance() { static Settings s; return s; }
    int m_resolution=-1, m_native_resolution_scale=100, m_fps=60, m_bitrate=10100;
    bool m_auto_adjust_bitrate=true, m_native_bitrate_preset=false;
    int resolution() const {return m_resolution;}
    /*SCALE*/
    int fps() const {return m_fps;}
    void save() {}
    /*SETTINGS*/
    void load(json_t* settings) {
        /*LOAD*/
    }
    json_t* stored() const {
        auto settings=json_object();
        /*SAVE*/
        return settings;
    }
};
/*READERS*/
struct SettingsTab {
    Header header;
    Slider slider;
    Selector resolution, resolutionScale, fps;
    Box parent;
    std::array<int,3> videoSelection{};
    VoidEvent::Subscription bitrateScreenSubscription;
    bool movingBitrateSlider=false;
    void refreshBitrate(bool);
    void setupBitratePreset();
    BooleanCell* toggle() { return static_cast<BooleanCell*>(parent.items.at(2)); }
    SettingsTab() {
        slider.parent=&parent;
        parent.items={&header,&slider};
        resolution.event.subscribe([](int x){Settings::instance().m_resolution=x;});
        resolutionScale.event.subscribe([](int x){Settings::instance().m_native_resolution_scale=x;});
        fps.event.subscribe([](int x){Settings::instance().m_fps=x;});
        setupBitratePreset();
    }
    ~SettingsTab();
};
/*UI*/
static void roundtrip(Settings& s) {
    auto saved=s.stored();
    const auto expected=s.bitrate();
    const auto enabled=s.auto_adjust_bitrate();
    s=Settings{};
    s.load(saved);
    json_decref(saved);
    assert(s.bitrate()==expected && s.auto_adjust_bitrate()==enabled);
}
int main() {
    using switch_video::stepKbps;
    assert(stepKbps(10091, true) == 10500 && stepKbps(10091, false) == 10000);
    assert(stepKbps(10500, true) == 11000 && stepKbps(10500, false) == 10000);
    assert(stepKbps(10800, true) == 11000 && stepKbps(10800, false) == 10500);
    for (int value = 500; value <= 100000; ++value) {
        auto left = stepKbps(value, false), right = stepKbps(value, true);
        assert(left % 500 == 0 && right % 500 == 0);
        assert(left >= 500 && right <= 100000);
        assert(value - left <= 500 && right - value <= 500);
        assert(value == 500 ? left == 500 : left < value);
        assert(value == 100000 ? right == 100000 : right > value);
    }
    // Reference values use the final even pixel dimensions and round to Mbps.
    constexpr int expected[][4]={{1,1,2,3},{2,3,4,6},{3,4,5,7},{5,7,10,14},{10,13,20,20},{20,20,20,20}};
    constexpr int heights[]={360,480,540,720,1080,1440};
    constexpr int fps[]={30,40,60,120};
    using switch_video::Mode;
    for (int i=0;i<6;i++) for(int j=0;j<4;j++) {
        auto mode=Mode::resolve(heights[i],100,fps[j],0,0);
        assert(mode.recommendedKbps()==1000*expected[i][j]);
    }
    assert(Mode::resolve(-1,75,60,1920,1080).recommendedKbps()==12000);
    assert(Mode::resolve(-1,50,60,1920,1080).recommendedKbps()==5000);
    assert(Mode::resolve(-1,75,60,1280,720).recommendedKbps()==5000);
    assert(Mode::resolve(-1,50,60,1280,720).recommendedKbps()==2000);
    assert(!Mode::resolve(-1,100,60,0,0).recommendedKbps());
    assert(Mode::resolve(-1,200,60,1920,1080).recommendedKbps()==20000);
    assert(!Mode::resolve(-1,300,60,1920,1080).recommendedKbps());
    assert(!Mode::resolve(2160,100,60,0,0).recommendedKbps());
    assert(!Mode::resolve(720,100,0,0,0).recommendedKbps());
    auto& s=Settings::instance();
    auto old=json_pack("{s:i}", "bitrate", 10123);
    s.load(old); json_decref(old);
    {
        SettingsTab tab;
        assert(s.bitrate()==10123 && tab.toggle()->on && tab.header.label=="10.1 Mbps");
        tab.fps.event.fire(60);
        assert(s.bitrate()==10123);
        tab.resolution.event.fire(1080);
        assert(s.bitrate()==20000 && tab.header.label=="20.0 Mbps");
        tab.fps.event.fire(30);
        assert(s.bitrate()==10000 && tab.header.label=="10.0 Mbps");
        tab.slider.setProgress(1.0f);
        assert(s.bitrate()==100000 && tab.header.label=="100.0 Mbps");
        tab.slider.setProgress((7600.f-500)/99500);
        tab.resolutionScale.event.fire(75);
        tab.fps.event.fire(30);
        assert(s.bitrate()==7600 && tab.header.label=="7.6 Mbps");
        tab.toggle()->select(false);
        tab.resolution.event.fire(-1);
        tab.fps.event.fire(60);
        assert(s.bitrate()==7600);
        roundtrip(s);
        tab.toggle()->select(true);
        assert(s.bitrate()==5000 && tab.header.label=="5.0 Mbps");
        tab.resolutionScale.event.fire(100);
        assert(s.bitrate()==10000 && tab.header.label=="10.0 Mbps");
        roundtrip(s);
        Application::resize(1920,1080);
        assert(s.bitrate()==20000 && tab.header.label=="20.0 Mbps");
        tab.toggle()->select(false);
        Application::resize(1280,720);
        assert(s.bitrate()==20000);
        tab.toggle()->select(true);
        tab.slider.setProgress((11200.f-500)/99500);
        roundtrip(s);
        Application::resize(1920,1080);
        assert(s.bitrate()==11200 && tab.header.label=="11.2 Mbps");
        delete tab.toggle();
    }
    Application::resize(1280,720);
    assert(s.bitrate()==11200);
}
"""


def main():
    src = ROOT / 'app/src'
    settings = (src / 'utils/Settings.hpp').read_text()
    code = (src / 'utils/Settings.cpp').read_text()
    tab = (src / 'settings_tab.cpp').read_text()
    start = settings.index('    [[nodiscard]] int bitrate() const;')
    selectors = settings[start:settings.index('#else', start)]
    scale = settings[settings.index('    [[nodiscard]] int native_resolution_scale()'):
                     settings.index('    [[nodiscard]] int fps()')]
    load = code[code.index('            if (json_t* resolution ='):code.index('            if (json_t* video_codec =')]
    load += code[code.index('            if (json_t* bitrate ='):code.index('            if (json_t* enable_hdr =')]
    # Use the same JSON field block as the Switch settings writer.
    start = code.index('            json_object_set_new(settings, "bitrate",')
    save = code[code.index('            json_object_set_new(settings, "resolution",'):
                code.index('            json_object_set_new(settings, "video_codec",')]
    save += code[start:code.index('            json_object_set_new(settings, "decoder_threads"', start)]
    getters = '\n'.join(method(code, s) for s in ('int Settings::recommended_bitrate()', 'int Settings::bitrate()'))
    ui = '\n'.join(method(tab, s) for s in ('void SettingsTab::refreshBitrate(', 'void SettingsTab::setupBitratePreset()',
                                            'SettingsTab::~SettingsTab()'))
    program = fixture.replace('/*SETTINGS*/', selectors).replace('/*LOAD*/', load).replace('/*SAVE*/', save)
    program = program.replace('/*SCALE*/', scale).replace('/*READERS*/', getters).replace('/*UI*/', ui)
    with tempfile.TemporaryDirectory() as d:
        exe = Path(d) / 'test'
        subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++17', *sys.argv[1:], '-DPLATFORM_SWITCH',
                        '-Iapp/src/streaming', '-Iextern/borealis/library/include',
                        '-x', 'c++', '-', '-l:libjansson.so.4', '-o', str(exe)],
                       input=program, cwd=ROOT, text=True, check=True)
        subprocess.run([str(exe)], check=True, cwd=d)
    print('PASS bitrate presets, slider, display changes and settings')


if __name__ == '__main__':
    main()
