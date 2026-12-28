// SPDX-License-Identifier: GPL-3.0-only
// Test the SDP and port state machine without a socket, audio device or server.
#include "../../app/src/foundation/Microphone.h"
#include "Limelight.h"
#include <assert.h>
#include <stddef.h>

CONNECTION_LISTENER_CALLBACKS ListenerCallbacks;

#define OPUS "a=rtpmap:96 opus/48000/2"
#define FORMAT "a=fmtp:96 minptime=20;useinbandfec=1"
static const char offer[] =
    "m=audio 48002 RTP/AVP 96\n" OPUS "\n" FORMAT "\na=ptime:20\na=maxptime:20\n";

int main(void) {
    // Discovery alone must never arm capture or request a microphone SETUP.
    assert(!foundationMicDescribe(offer, true));
    assert(foundationMicAvailable() && !foundationMicReady());
    foundationMicRequest(true);
    assert(foundationMicDescribe(offer, true));
    assert(!foundationMicReady());
    foundationMicSetPort(0);
    assert(!foundationMicReady());
    foundationMicSetPort(48002);
    assert(foundationMicReady());

    // A reconnect forgets the old port and consumes the request only once.
    assert(!foundationMicDescribe(offer, true));
    assert(!foundationMicReady());
    foundationMicRequest(true);
    assert(!foundationMicDescribe(offer, false));
    assert(!foundationMicAvailable() && !foundationMicReady());
    assert(!foundationMicDescribe(offer, true));
    foundationMicRequest(true);
    foundationMicRequest(false);
    assert(!foundationMicDescribe(offer, true));
    foundationMicRequest(true);
    assert(foundationMicDescribe("v=0\r\nm=audio 65535 RTP/AVP 97 96\r\n"
                                 FORMAT ";stereo=0\r\n" OPUS, true));

    const char* absent[] = {NULL, "", OPUS, FORMAT,
        OPUS "\n" FORMAT,
        "m=audio 0 RTP/AVP 96\n" OPUS "\n" FORMAT,
        "m=audio 65536 RTP/AVP 96\n" OPUS "\n" FORMAT,
        "m=audio 48002 RTP/AVP 196\n" OPUS "\n" FORMAT,
        "m=audio 48002 RTP/AVP 96\n" OPUS "\n" FORMAT "0",
        "m=audio 48002 RTP/AVP 96\n" OPUS "0\n" FORMAT "\n",
        "m=audio 48002 RTP/AVP 96\n" OPUS "\nm=video 48000 RTP/AVP 96\n" FORMAT "\n"};
    for (size_t i = 0; i < sizeof(absent) / sizeof(absent[0]); ++i) {
        foundationMicRequest(true);
        assert(!foundationMicDescribe(absent[i], true));
        assert(!foundationMicAvailable() && !foundationMicReady());
    }
}
