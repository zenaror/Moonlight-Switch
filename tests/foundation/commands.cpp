#include "../../app/src/foundation/Commands.hpp"
#include <cassert>
int main() {
    using namespace foundation;
    assert(parseCommands("null").empty());
    assert(parseCommands(R"([{"name":"a","id":"x&b=y"}])").empty());
    assert(parseCommands(R"([{"name":"a","id":"x"},{"name":"b","id":"x"}])").empty());
    auto list = parseCommands(R"([{"name":"Test","id":"abc-1","cmd":"ignored"}])");
    assert(list.size() == 1 && commandPath(list, 0) == "/supercmd?cmdId=abc-1");
    assert(commandPath(list, 1).empty());
    assert(parseCommands(R"([{"name":"a\u001b","id":"x"}])").empty());
    const std::string ack = R"(<root status_code="200"><supercmd>1</supercmd></root>)";
    assert(commandAcknowledged(ack));
    assert(commandAcknowledged("<?xml version='1.0'?>\n" + ack));
    assert(!commandAcknowledged(ack + ack));
    assert(!commandAcknowledged("<!-- " + ack + " --><root status_code='403'/>"));
    assert(!commandAcknowledged("<root status_code='200'><bitrate>1</bitrate></root>"));
    assert(!commandAcknowledged("<root status_code='200'><supercmd>0</supercmd></root>"));
    assert(!commandAcknowledged("<root status_code='403'><supercmd>1</supercmd></root>"));
    assert(!commandAcknowledged("<!DOCTYPE root>" + ack));
}
