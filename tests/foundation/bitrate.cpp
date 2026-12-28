// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/foundation/Bitrate.hpp"
#include <cassert>
using namespace foundation;

int main() {
    assert(bitratePath("Moonlight-ABC", 500) == "/bitrate?bitrate=500&clientname=Moonlight-ABC");
    assert(bitratePath("", 500).empty());
    assert(bitratePath("test&clientname=another", 500).empty());
    assert(bitratePath("A", 0).empty());
    assert(bitratePath("A", 800001).empty());
    const std::string probe = R"(<root status_code="400" status_message="Missing bitrate parameter"><bitrate>0</bitrate></root>)";
    const std::string ack = R"(<root status_code="200" clientname="A" bitrate="8000"><bitrate>1</bitrate></root>)";
    assert(bitrateResponse(probe));
    assert(!bitrateResponse(ack));
    assert(!bitrateResponse(probe, "A", 8000));
    assert(bitrateResponse(ack, "A", 8000));
    assert(!bitrateResponse(ack, "B", 8000));
    assert(!bitrateResponse(ack, "A", 10000));
    assert(!bitrateResponse(ack + ack, "A", 8000));
    assert(!bitrateResponse(R"(<root status_code="404"><bitrate>0</bitrate></root>)"));
    assert(!bitrateResponse("<html>404</html>"));
    assert(!bitrateResponse(std::string(4097, 'x')));
    assert(!bitrateResponse("<!DOCTYPE root>" + probe));
    assert(!bitrateResponse("<root"));
}
