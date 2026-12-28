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
}
