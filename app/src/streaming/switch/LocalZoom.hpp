// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

namespace vplus {
// Display-space crop, shared only on the UI/render thread. The image and
// the pointer use inverse transforms. No texture allocation or host resize.
class LocalZoom {
public:
    struct Point { float x, y; };
    struct Rect { float x, y, width, height; };
    using Clock = std::chrono::steady_clock;
    // Switch 1 reports HID panel units in both display modes. Borealis
    // divides them by the UI scale. Undo that division before normalizing
    // against the panel, even when the framebuffer is 1920 by 1080.
    static constexpr float panelWidth = 1280, panelHeight = 720;
    static Point contact(float x, float y, float uiScale) {
        return {x * uiScale / panelWidth, y * uiScale / panelHeight};
    }
private:
    bool active = false, drain = false, moved = false;
    int fingers = 0;
    float factor = 1, left = 0, top = 0, distance = 0;
    Point start{}, anchor{};
    Clock::time_point down{};

    static float length(Point a, Point b, float w, float h) {
        return std::hypot((a.x - b.x) * w, (a.y - b.y) * h);
    }
    void move(Point from, Point to, float next) {
        const auto at = source(from);
        factor = std::clamp(next, 1.f, 3.f);
        const float edge = 1 - 1 / factor;
        left = std::clamp(at.x - to.x / factor, 0.f, edge);
        top = std::clamp(at.y - to.y / factor, 0.f, edge);
    }
public:
    bool enabled() const { return active; }
    float scale() const { return factor; }
    void cancel() { fingers = 0; drain = true; }
    void set(float scale) {
        active = std::isfinite(scale) && scale >= 1;
        factor = active ? std::min(3.f, scale) : 1;
        left = top = .5f * (1 - 1 / factor);
        cancel();
    }
    Rect viewport(float w, float h) const {
        return {-left * w * factor, -top * h * factor, w * factor, h * factor};
    }
    Point source(Point p) const {
        return {std::clamp(left + p.x / factor, 0.f, 1.f),
                std::clamp(top + p.y / factor, 0.f, 1.f)};
    }

    // Points are normalized. Defer a click until release so an initial
    // single contact cannot leak into a pinch or a drag on the host.
    std::optional<Point> update(int count, Point a, Point b, float w, float h, Clock::time_point now) {
        if (!count) {
            const bool tap = active && !drain && fingers == 1 && !moved &&
                             now >= down && now - down <= std::chrono::milliseconds(350);
            drain = false;
            fingers = 0;
            if (tap) return source(start);
            return {};
        }
        if (!active || drain) return {};
        if (count >= 3) {
            set(1);
            return {};
        }
        if (w <= 0 || h <= 0 || !std::isfinite(w) || !std::isfinite(h) ||
            !std::isfinite(a.x) || !std::isfinite(a.y) ||
            !std::isfinite(b.x) || !std::isfinite(b.y)) {
            cancel();
            return {};
        }
        if (count == 2) {
            const Point mid{(a.x + b.x) * .5f, (a.y + b.y) * .5f};
            const float span = std::max(12.f, length(a, b, w, h));
            if (fingers == 2) move(anchor, mid, factor * span / distance);
            anchor = mid;
            distance = span;
            moved = true;
        } else if (fingers == 2) {
            // A pinch ending one finger at a time is never a tap.
            cancel();
            return {};
        } else if (fingers == 0) {
            down = now;
            start = anchor = a;
            moved = false;
        } else if (moved || length(start, a, w, h) >= 9) {
            move(anchor, a, factor);
            anchor = a;
            moved = true;
        }
        fingers = count;
        return {};
    }
};

inline LocalZoom& zoom() {
    static LocalZoom value;
    return value;
}
}
