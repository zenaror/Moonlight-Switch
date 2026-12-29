// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Limelight.h>

namespace game {
// The mouse overlay owns these clicks. The stream below it has already
// dropped its input and cannot tell which trigger the overlay forwarded.
class OverlayMouseButtons {
    struct Trigger {
        int sent = 0;
        bool waitForUp = false;

        void release() {
            // Keep the original mapping until the release is queued.
            if (!sent) return;
            if (LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, sent) == 0)
                sent = 0;
            else
                waitForUp = true;
        }

        void sample(bool held, int button) {
            if (!held) waitForUp = false;
            if (!held || waitForUp) {
                release();
            } else if (!sent && LiSendMouseButtonEvent(BUTTON_ACTION_PRESS, button) == 0) {
                sent = button;
            }
        }
    } zr, zl;

public:
    void update(bool rightTrigger, bool leftTrigger, bool swap) {
        zr.sample(rightTrigger, swap ? BUTTON_MOUSE_RIGHT : BUTTON_MOUSE_LEFT);
        zl.sample(leftTrigger, swap ? BUTTON_MOUSE_LEFT : BUTTON_MOUSE_RIGHT);
    }

    void cancel() {
        // A trigger still held when the keyboard closes is not a new click.
        zr.waitForUp = zl.waitForUp = true;
        zr.release();
        zl.release();
    }
};
} // namespace game
