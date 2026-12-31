// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/streaming/switch/GyroAim.hpp"
#include "../../app/src/streaming/switch/LocalZoom.hpp"
#include "../../app/src/streaming/switch/QuickWheel.hpp"
#include <cassert>
#include <limits>

using namespace std::chrono_literals;

static void gyro() {
    vplus::GyroAim control;
    auto now = std::chrono::steady_clock::time_point{} + 1s;
    float x = .2f, y = -.3f;
    auto tick = [&](float pitch, float yaw, bool held = true) {
        now += 10ms;
        control.sample(pitch, yaw, 0, now);
        return control.apply(held, x, y, now);
    };
    assert(!control.local());
    assert(!tick(3, 2).x && x == .2f && y == -.3f);
    control.configure({vplus::AimMode::Stick, 100, 0});
    assert(control.local());
    tick(-.01f, .013f);
    assert(x == .2f && y == -.3f);
    tick(.5f, -.6f, false);
    assert(x == .2f && y == -.3f);
    tick(.5f, -.6f);
    assert(x > .5f && y < -.5f);
    x = .2f; y = -.3f;
    // The next physical poll provides the stick values, not the previous mix.
    tick(1, 1, false);
    assert(x == .2f && y == -.3f);
    control.configure({vplus::AimMode::Stick, 200, 3});
    tick(9, -9);
    assert(x == -1 && y == 1);
    x = y = 0;
    tick(NAN, std::numeric_limits<float>::infinity());
    assert(!x && !y);

    control.configure({vplus::AimMode::Mouse, 100, 0});
    assert(tick(1, 1).x == 0);
    auto delta = tick(1, -1);
    assert(delta.x == 7 && delta.y == -7 && !x && !y);
    assert(!control.apply(true, x, y, now).x);
    assert(!tick(0, -.05f).x);
    int pixels = 0;
    for (int i = 0; i < 100; ++i) pixels += tick(0, -.05f).x;
    assert(pixels >= 27 && pixels <= 28);
    assert(!tick(3, 3, false).x && !tick(3, 3).x);
    now += 1s;
    assert(!tick(0, 5).x); // no catch-up movement after sleep
    control.sample(1, 1, 0, now);
    assert(!control.apply(true, x, y, now + 100ms).x);
    control.configure({vplus::AimMode::Mouse, 50, 1});
    tick(0, 0);
    delta = tick(1, -1);
    assert(delta.x == -3 && delta.y == -3);
    control.configure({vplus::AimMode(9), 100, 0});
    assert(!control.local());
}

static void horizontalAxis() {
    using vplus::AimMode;
    using vplus::HorizontalAxis;
    vplus::GyroAim control;
    auto now = std::chrono::steady_clock::time_point{} + 1s;
    float x = 0, y = 0;
    auto tick = [&](float rawX, float rawY, float rawZ, bool held = true) {
        now += 10ms;
        control.sample(rawX, rawZ, -rawY, now); // handheld sensor event
        return control.apply(held, x, y, now);
    };
    for (const auto axis : {HorizontalAxis::Z, HorizontalAxis::Y}) {
        const bool z = axis == HorizontalAxis::Z;
        const int sign = z ? 1 : -1;
        control.configure({AimMode::Mouse, 100, 0, axis});
        assert(!tick(0, 1, -1).x);
        assert(!tick(0, z ? 1 : 0, z ? 0 : 1).x); // ignore the other axis
        const auto mouse = tick(1, 1, -1);
        assert(mouse.x == sign * 7 && mouse.y == -7);
        assert(!tick(0, 1, -1, false).x);

        control.configure({AimMode::Stick, 100, 0, axis});
        x = y = 0;
        tick(0, z ? 1 : 0, z ? 0 : 1);
        assert(!x && !y);
        tick(1, 1, -1);
        assert(x * sign > .6f && y < -.6f);
        control.configure({AimMode::Stick, 100, 1, axis});
        x = y = 0;
        tick(1, 1, -1);
        assert(x * sign < -.6f && y < -.6f);
        x = .2f; y = -.3f;
        tick(1, 1, -1, false);
        assert(x == .2f && y == -.3f);
    }
    control.configure({AimMode::Mouse, 100, 0});
    tick(0, 0, 0);
    assert(tick(0, -1, 1).x == -7); // default is Z
    control.configure({AimMode::Mouse, 100, 0, HorizontalAxis::Y});
    assert(!tick(0, -1, 1).x); // no jump or residual motion on axis change
    assert(tick(0, -1, 1).x == 7);
    control.configure({AimMode::Native, 100, 0, HorizontalAxis::Y});
    assert(!control.local() && !tick(0, -1, 1).x);
}

static void outputInversion() {
    using namespace vplus;
    GyroAim control;
    auto now = std::chrono::steady_clock::time_point{} + 1s;
    constexpr float physicalX = .25f, physicalY = -.2f;
    for (const auto axis : {HorizontalAxis::Z, HorizontalAxis::Y}) {
        for (int mask = 0; mask <= 3; ++mask) {
            float x = physicalX, y = physicalY;
            auto tick = [&](bool held = true) {
                now += 10ms;
                control.sample(.5f, -1.f, 1.f, now);
                return control.apply(held, x, y, now);
            };
            const int signX = mask & Aim::InvertX ? -1 : 1;
            const int signY = mask & Aim::InvertY ? -1 : 1;
            control.configure({AimMode::Mouse, 100, mask, axis});
            tick();
            const auto mouse = tick();
            assert(mouse.x == 7 * signX && mouse.y == -3 * signY);
            assert(x == physicalX && y == physicalY);
            const auto released = tick(false);
            assert(!released.x && !released.y);
            control.configure({AimMode::Stick, 100, mask, axis});
            tick(false);
            assert(x == physicalX && y == physicalY);
            tick();
            assert(std::abs(x - physicalX - signX * .985f * .65f) < 1e-5f);
            assert(std::abs(y - physicalY + signY * .485f * .65f) < 1e-5f);
            control.configure({AimMode::Native, 100, mask, axis});
            x = physicalX;
            y = physicalY;
            const auto native = tick();
            assert(!control.local() && !native.x && !native.y);
            assert(x == physicalX && y == physicalY);
        }
    }
}

static void zoom() {
    vplus::LocalZoom z;
    using Point = vplus::LocalZoom::Point;
    auto now = std::chrono::steady_clock::time_point{} + 1s;
    auto touch = [&](int fingers, Point a = {}, Point b = {}) {
        return z.update(fingers, a, b, 1280, 720, now += 16ms);
    };
    assert(!z.enabled() && z.scale() == 1);
    for (const float uiScale : {1.f, 1.5f}) {
        // Replay a symmetric pinch around (640, 360) in HID units. The
        // same point must stay under the fingers in either display mode.
        auto contact = [&](float x) { return z.contact(x / uiScale, 360 / uiScale, uiScale); };
        z.set(1);
        touch(0);
        touch(2, contact(475), contact(805));
        touch(2, contact(310), contact(970));
        assert(!touch(0) && std::abs(z.scale() - 2) < .0001f);
        const auto center = z.source({.5f, .5f});
        assert(std::abs(center.x - .5f) < .0001f && std::abs(center.y - .5f) < .0001f);
        touch(1, contact(640));
        auto target = touch(0);
        assert(target && std::abs(target->x - .5f) < .0001f && std::abs(target->y - .5f) < .0001f);
    }
    z.set(2);
    touch(1, {.4f, .6f});
    assert(!touch(0)); // switching modes with a contact down
    touch(1, {.1f, .7f});
    auto tap = touch(0);
    assert(tap && std::abs(tap->x - .3f) < .0001 && std::abs(tap->y - .6f) < .0001);
    touch(1, {.25f, .5f});
    touch(2, {.25f, .5f}, {.75f, .5f});
    touch(2, {0, .5f}, {1, .5f});
    assert(z.scale() == 3);
    touch(1, {.25f, .5f});
    assert(!touch(0));
    touch(1, {.1f, .1f});
    touch(1, {.9f, .9f});
    assert(!touch(0));
    assert(std::abs(z.source({0,0}).x - 1.f / 15) < .0001);
    touch(1, {.1f, .1f});
    touch(1, {.9f, .9f});
    assert(!touch(0));
    assert(z.source({0, 0}).x == 0 && z.source({0, 0}).y == 0);
    for (auto size : {720, 1080}) {
        const float h = size, w = size * 16 / 9;
        for (int step = 1; step <= 100; ++step) {
            touch(1, {.70f, .70f});
            touch(1, {.68f, .65f});
            assert(!touch(0));
            auto viewport = z.viewport(w, h);
            assert(viewport.x <= 0 && viewport.y <= 0);
            assert(viewport.width + viewport.x >= w - .01 && viewport.height + viewport.y >= h - .01);
            const auto source = z.source({.3f, .47f});
            assert(std::abs(source.x * viewport.width + viewport.x - w * .3f) < .01);
            assert(std::abs(source.y * viewport.height + viewport.y - h * .47f) < .01);
        }
    }
    touch(3);
    assert(z.scale() == 1 && !touch(0));
    touch(1, {.4f, .8f});
    now += 400ms;
    assert(!touch(0));
    z.set(NAN);
    assert(!z.enabled() && !touch(0));
}

static void shortcuts() {
    vplus::QuickWheel wheel;
    auto now = std::chrono::steady_clock::time_point{} + 1s;
    auto tick = [&](bool l = false, bool r = false, float x = 0, float y = 0, bool back = false) {
        return wheel.update(l, r, x, y, back, now += 16ms);
    };
    assert(tick(true, true) == -1 && !wheel.blocking());
    tick();
    assert(tick(true) == -1 && !wheel.blocking());
    tick(true, true);
    assert(wheel.visible() && wheel.selected() == -1);
    assert(tick() == -1 && !wheel.blocking());
    tick(true, true, 0, -1);
    assert(tick() == 0 && !wheel.blocking()); // simultaneous D-pad and stick release
    assert(tick() == -1);
    tick(true, true, 1, 0, true);
    assert(!wheel.blocking() && tick() == -1);
    tick(true, true, 0, -1);
    assert(wheel.selected() == 0);
    tick(true, true, 1);
    assert(wheel.selected() == 1);
    tick(true, true, 0, 1);
    assert(wheel.selected() == 2);
    tick(true, true, -1);
    assert(wheel.selected() == 3);
    assert(tick(true, false, -1) == -1 && wheel.blocking() && !wheel.visible());
    assert(tick(false, false, -1) == -1);
    assert(tick() == 3 && !wheel.blocking());
    assert(tick() == -1);
    tick(true, true, 1);
    tick(true, true, .05f);
    assert(tick() == -1 && !wheel.blocking());
    tick(true, true, 1);
    wheel.cancel();
    assert(!wheel.blocking() && tick() == -1 && !wheel.visible());
    tick(true, true, 1);
    assert(tick(true, true, 1, 0, true) == -1 && !wheel.blocking());
    tick(true, true, 1);  // still held, no second opening
    assert(!wheel.blocking());
    tick();
    tick(true, true, 0, -1);
    tick(false, false, 0, -1);
    assert(wheel.centering());
    assert(tick(false, false, 0, -.4f, true) == -1 && !wheel.blocking());
    tick();
    tick(true, true, -1);
    tick(false, false, -.7f);
    now += 1500ms;
    assert(tick(false, false, -.4f) == -1 && !wheel.blocking());
    assert(tick() == -1);
    tick(true, true, 1);
    tick(false, false, .7f);
    now += 2s;
    assert(tick() == -1 && !wheel.blocking());
}

int main() {
    using vplus::Action;
    for (Action item : {Action::Panel, Action::Mouse, Action::Keyboard, Action::Aim,
                        Action::Zoom, Action::Mute, Action::None}) {
        assert(vplus::availableAction(item, true) == item);
        assert(vplus::availableAction(item, false) == (item == Action::Mute ? Action::None : item));
    }
    gyro();
    horizontalAxis();
    outputInversion();
    zoom();
    shortcuts();
}
