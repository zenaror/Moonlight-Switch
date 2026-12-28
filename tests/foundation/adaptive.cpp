// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/foundation/AdaptiveBitrate.hpp"
#include <cassert>
#include <climits>

using namespace foundation;
int main() {
    const auto balanced = AbrMode::Balanced;
    const auto quality = AbrMode::Quality;
    const auto latency = AbrMode::LowLatency;
    assert(abrRange(balanced, 40000, 100000).maximum == 80000);
    assert(abrRange(balanced, 40000, 100000).minimum == 12000);
    assert(abrRange(quality, 40000, 100000).maximum == 60000);
    assert(abrRange(quality, 40000, 100000).minimum == 20000);
    assert(abrRange(latency, 40000, 100000).maximum == 48000);
    assert(abrRange(latency, 40000, 100000).minimum == 2000);
    assert(abrRange(quality, 10100, 100000).maximum == 15150);
    assert(abrRange(balanced, INT_MAX, INT_MAX).maximum == INT_MAX);
    assert(abrRange(balanced, 40000, 50000).maximum == 50000);
    assert(abrRange(latency, 40000, 1000).minimum == 1000);
    assert(!abrRange(quality, 100, 1000).maximum);
    AdaptiveBitrate a;
    Window ok{60,0,60,60,9,false}, idle{2,0,2,2,1,false}, slow{60,0,60,50,18,false};
    AbrRange range{2000, 10000};
    assert(a.next(10000,range,60,{55,5,55,55,8,false}, balanced) == 7000);
    for(int n=0;n<6;n++) assert(a.next(7000,range,60,ok,balanced) == 7000);
    assert(a.next(7000,range,60,ok,balanced) == 7140);
    for(int n=0;n<20;n++) assert(a.next(7140,range,60,idle,balanced) == 7140);
    assert(a.next(10000,range,60,slow,balanced) == 10000);
    assert(a.next(10000,range,60,slow,balanced) == 9000);
    a.reset();
    Window protectedStream{60,0,60,60,9,false,true};
    int reports = 0;
    for (int n = 0; n < 1800; ++n) reports += a.shouldReport(10000, range, 60, ok);
    assert(reports == 360);
    assert(a.shouldReport(10000, range, 60, ok));
    assert(!a.shouldReport(10000, range, 60, ok));
    assert(a.shouldReport(10000, range, 60, {59,1,59,59,9,false}));
    assert(a.shouldReport(10000, range, 60, ok));
    assert(!a.shouldReport(10000, range, 60, protectedStream));
    assert(a.shouldReport(10000, range, 60, ok));
    assert(!a.shouldReport(7000, range, 60, slow));
    assert(!a.shouldReport(7000, range, 60, idle));
    assert(!a.shouldReport(7000, range, 60, protectedStream));
    for (int n = 0; n < 20; ++n) assert(a.shouldReport(7000, range, 60, ok));
    a.reset();
    assert(a.shouldReport(10000, range, 60, ok));
    assert(!a.shouldReport(10000, range, 60, ok));
    a.reset();
    assert(a.shouldReport(10000, range, 60, ok));
    for(int n=0;n<15;n++) assert(a.next(7000,range,60,protectedStream,quality) == 7000);
    assert(a.next(7000,range,60,ok,quality) == 7000);
    assert(a.next(7000,range,60,ok,quality) == 7000);
    assert(a.next(7000,range,60,ok,quality) == 7350);
    assert(!idle.canIncrease(60) && !slow.canIncrease(60) && !protectedStream.canIncrease(60));
    ok.decodeMs = NAN;
    assert(!ok.canIncrease(60));
    for (unsigned fps : {30u, 60u}) {
        for (int base : {500, 1800, 2000, 10100, 100000}) {
            for (auto mode : {balanced, quality, latency}) {
                a.reset();
                int rate = base;
                const auto bounds = abrRange(mode, base, 100000);
                assert(bounds.minimum <= base && bounds.maximum >= base);
                assert(bounds.minimum >= 500 && bounds.maximum <= 100000);
                Window burst{fps - 4, 4, float(fps), float(fps), 9, false};
                Window stable{fps, 0, float(fps), float(fps), 9, false};
                for (int i = 0; i < 12; ++i) {
                    const int next = a.next(rate, bounds, fps, burst, mode);
                    assert(next <= rate && next >= bounds.minimum);
                    rate = next;
                }
                if (bounds.minimum < base) assert(rate < base);
                for (int i = 0; i < 500; ++i) {
                    const int next = a.next(rate, bounds, fps, stable, mode);
                    assert(next >= rate && next <= bounds.maximum);
                    rate = next;
                }
                assert(rate == bounds.maximum);
            }
        }
    }
}
