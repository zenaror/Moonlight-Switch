// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/streaming/switch/OverlayMouseButtons.hpp"
#include <cassert>
#include <set>

static std::set<int> pressed;
static int events;
static bool reject;

extern "C" int LiSendMouseButtonEvent(char action, int which) {
    assert(which == BUTTON_MOUSE_LEFT || which == BUTTON_MOUSE_RIGHT);
    if (reject) {
        reject = false;
        return -1;
    }
    if (action == BUTTON_ACTION_PRESS)
        assert(pressed.insert(which).second);
    else
        assert(action == BUTTON_ACTION_RELEASE && pressed.erase(which) == 1);
    ++events;
    return 0;
}

int main() {
    for (bool swap : {false, true}) {
        for (int mask : {1, 2, 3}) {
            game::OverlayMouseButtons buttons;
            const bool zr = mask & 1, zl = mask & 2;
            const int count = zr + zl;
            events = 0;
            buttons.update(zr, zl, swap);
            buttons.update(zr, zl, swap);
            assert(pressed.count(BUTTON_MOUSE_LEFT) == (swap ? zl : zr));
            assert(pressed.count(BUTTON_MOUSE_RIGHT) == (swap ? zr : zl));
            assert(events == count);
            buttons.cancel();
            buttons.cancel();
            // The overlay may still draw while fading or resuming.
            buttons.update(zr, zl, swap);
            assert(pressed.empty() && events == 2 * count);
            buttons.update(false, false, swap);
            buttons.update(zr, zl, swap);
            buttons.update(false, false, !swap);
            assert(pressed.empty() && events == 4 * count);
        }
    }
    game::OverlayMouseButtons mouse;
    events = 0;
    reject = true;
    mouse.update(true, false, false);
    mouse.update(false, false, false);
    assert(pressed.empty() && events == 0);
    reject = true;
    mouse.update(false, true, false);
    mouse.update(false, true, false);
    assert(pressed.count(BUTTON_MOUSE_RIGHT) && events == 1);
    reject = true;
    mouse.cancel();
    assert(pressed.size() == 1);
    mouse.cancel();
    assert(pressed.empty() && events == 2);
    mouse.update(false, false, false);
    mouse.update(true, false, false);
    reject = true;
    mouse.update(false, false, false);
    mouse.update(true, false, false);
    assert(pressed.empty() && events == 4);
    // One held trigger cannot block the other after it has been released.
    mouse.update(true, true, false);
    assert(pressed == std::set<int>{BUTTON_MOUSE_RIGHT});
    mouse.cancel();
    assert(pressed.empty() && events == 6);
}
