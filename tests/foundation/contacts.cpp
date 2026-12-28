// SPDX-License-Identifier: GPL-3.0-only
#include "../../app/src/foundation/TouchpadState.hpp"
#include <cassert>
#include <limits>
#include <vector>

static int status;
static unsigned attempts;
static std::vector<FoundationContact> last;
int foundationSendTouchpad(const FoundationContact* contacts, unsigned count, uint16_t w, uint16_t h) {
    assert(count && count <= FOUNDATION_PAD_MAX && w == 137 && h == 77);
    ++attempts;
    last.assign(contacts, contacts + count);
    return status;
}

int main() {
    foundation::TouchpadState pad(137, 77);
    pad.begin();
    pad.contact(1, std::numeric_limits<float>::infinity(), 0.f);
    pad.contact(2, 0.f, std::numeric_limits<float>::quiet_NaN());
    pad.submit();
    pad.cancel();
    assert(!attempts);

    auto five = [&] {
        pad.begin();
        for (int i = 0; i < 6; ++i) pad.contact(i, i * .25f, i - 1.f);
        pad.submit();
    };
    status = -1;
    five();
    assert(last.size() == 5 && last[0].y == 0 && last[2].x == 32768);
    assert(last[4].x == 65535 && last[4].y == 65535);
    status = 0;
    five();
    for (auto& c : last) assert(c.event == LI_TOUCH_EVENT_DOWN);
    pad.begin();
    for (int i = 5; i > 0; --i) pad.contact(i, .2f, 1.5f);
    pad.submit();
    assert(last.size() == 5 && last[0].event == LI_TOUCH_EVENT_UP);
    for (int i = 1; i < 5; ++i)
        assert(last[i].event == LI_TOUCH_EVENT_MOVE && last[i].id == unsigned(i));
    pad.begin();
    pad.contact(5, 1.f, 0.f);
    pad.contact(5, 0.f, 1.f);
    pad.submit();
    assert(last.size() == 5 && last[4].id == 5 && last[4].event == LI_TOUCH_EVENT_DOWN);
    assert(last[4].x == 65535 && !last[4].y);

    status = -1;
    pad.begin();
    pad.submit();
    assert(last.size() == 1 && last[0].event == LI_TOUCH_EVENT_UP && pad.cancelling());
    five();
    assert(last.size() == 1 && last[0].event == LI_TOUCH_EVENT_CANCEL && pad.cancelling());
    status = 0;
    five();
    assert(last.size() == 1 && last[0].id == 5 && !pad.cancelling());
    five();
    for (auto& c : last) assert(c.event == LI_TOUCH_EVENT_DOWN);

    status = -1;
    pad.cancel();
    assert(pad.cancelling());
    for (auto& c : last) assert(c.event == LI_TOUCH_EVENT_CANCEL);
    const auto before = attempts;
    pad.reset();
    status = 0;
    pad.cancel();
    assert(!pad.cancelling() && attempts == before);
    five();
    for (auto& c : last) assert(c.event == LI_TOUCH_EVENT_DOWN);
    pad.cancel();
    assert(last.size() == 5 && !pad.cancelling());
    pad.cancel();
    assert(attempts == before + 2);
}
