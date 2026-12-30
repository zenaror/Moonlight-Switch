// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/foundation/AdaptiveBitrate.hpp"
#include <cassert>
#include <climits>

using namespace foundation;

static void checkCadence(AbrMode mode, int fps) {
    AdaptiveBitrate logic;
    const auto bounds = abrRange(mode, 18100, 100000);
    const int base = bounds.base;
    assert(base == 18100);
    const unsigned full = unsigned(fps);
    const unsigned low = full * 5 / 6;
    const Window ok{full, 0, float(full), float(full), 10, false};
    const Window slowSource{low, 0, float(low), float(low), 10, false};
    assert(slowSource.canIncrease(fps) && !slowSource.atCadence(fps));
    assert(slowSource.atCadence(int(low)));
    // At 60 FPS the latest half second may show 60 while only 50
    // frames arrived over the whole second. The inverse can occur too.
    auto jump = ok;
    jump.received = low;
    assert(!jump.atCadence(fps));
    jump = slowSource;
    jump.received = full;
    assert(!jump.atCadence(fps));
    jump = ok;
    jump.received = full / 2;
    jump.sampleMs = 500;
    assert(jump.atCadence(fps) && jump.canIncrease(fps));
    jump.sampleMs = 0;
    assert(!jump.canIncrease(fps) && !jump.atCadence(fps));
    jump = ok;
    jump.received = full * 3 / 2;
    jump.sampleMs = 1500;
    assert(jump.atCadence(fps));
    jump.received = full * 9 / 10;
    jump.sampleMs = 1000;
    assert(jump.atCadence(fps));
    --jump.received;
    assert(!jump.atCadence(fps));

    auto hold = [&](int rate, const Window& sample) {
        assert(logic.next(rate, bounds, fps, sample, mode) == rate);
        assert(!logic.shouldReport(rate, bounds, fps, sample));
    };
    // No probes or cuts on a slower source. One good snapshot in five
    // must not feed an already primed host controller.
    for (int i = 1; i <= 60; ++i)
        hold(base, i % 5 == 0 ? ok : slowSource);
    hold(base, {2, 0, 2, 2, 9, false});
    hold(base, ok);
    hold(base, {full, 0, float(full), float(full), 10, false, true});
    hold(base, ok);
    assert(logic.next(base, bounds, fps, ok, mode) == base);
    assert(logic.shouldReport(base, bounds, fps, ok));
    for (int i = 0; i < 10; ++i) hold(base + 500, slowSource);

    // Never suppress losses. A healthy lower-rate source can still
    // recover from the cut up to the user's base, without overshooting it.
    Window loss{full - 4, 4, float(full - 4), float(full - 4), 10, false};
    int rate = logic.next(base, bounds, fps, loss, mode);
    assert(rate < base && logic.shouldReport(base, bounds, fps, loss, true));
    for (int i = 0; i < 100; ++i) {
        const int next = logic.next(rate, bounds, fps, slowSource, mode);
        assert(next >= rate && next <= base);
        assert(!logic.shouldReport(rate, bounds, fps, slowSource));
        rate = next;
    }
    assert(rate == base);
    hold(base, ok);
    for (int i = 0; i < 5; ++i) {
        const int next = logic.next(rate, bounds, fps, ok, mode);
        assert(logic.shouldReport(rate, bounds, fps, ok));
        rate = next;
    }
    assert(rate > base);
    hold(rate, slowSource);
    logic.reset();
    assert(logic.next(base, bounds, fps, ok, mode) == base);
    assert(logic.shouldReport(base, bounds, fps, ok));
}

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
    // A gap alone still goes to the server. With sustained local pressure
    // only substitute a direct reduction when its loss rule would do nothing.
    auto reportOnSecond = [&](Window window, int fps, int expected) {
        a.reset();
        assert(a.next(10000, range, fps, window, balanced) == 10000);
        assert(a.shouldReport(10000, range, fps, window, false));
        const int local = a.next(10000, range, fps, window, balanced);
        assert(local == expected);
        const bool report = a.shouldReport(10000, range, fps, window, local < 10000);
        assert(a.shouldReport(10000, range, fps, ok, false));
        return report;
    };
    assert(reportOnSecond({59,1,59,59,9,false}, 60, 9000));
    assert(!reportOnSecond({59,1,59,50,9,false}, 60, 9000));
    assert(!reportOnSecond({59,1,59,59,18,false,true}, 60, 9000));
    assert(!reportOnSecond({59,1,59,59,9,true}, 60, 9000));
    assert(!reportOnSecond({49,1,49,49,9,true}, 60, 9000)); // exactly 2%
    assert(reportOnSecond({48,1,48,48,9,true}, 60, 9000));
    assert(reportOnSecond({29,1,29,20,39,true}, 30, 9000));
    a.reset();
    Window emergency{56,4,56,44,19,true};
    assert(a.next(10000, range, 60, emergency, balanced) == 7000);
    assert(a.shouldReport(10000, range, 60, emergency, true));
    a.reset();
    Window atFloor{59,1,59,59,9,true};
    for (int n = 0; n < 5; ++n) {
        const int local = a.next(2000, range, 60, atFloor, balanced);
        assert(local == 2000);
        assert(a.shouldReport(2000, range, 60, atFloor, local < 2000));
    }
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
        for (auto mode : {balanced, quality, latency}) checkCadence(mode, int(fps));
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
