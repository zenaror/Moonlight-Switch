#include "../../app/src/foundation/Displays.hpp"
#include <cassert>
int main() {
    using foundation::parseDisplays;
    assert(parseDisplays("{}").empty());
    assert(parseDisplays(R"({"status_code":403,"displays":[{"device_id":"x"}]})").empty());
    assert(parseDisplays(R"({"status_code":200,"displays":[],"vdd":{"capability_version":1,"state":"missing"}})").empty());
    auto d = parseDisplays(R"({"status_code":200,"displays":[{},{"device_id":"a&b =","friendly_name":"TV"}],"vdd":{"capability_version":1,"state":"ready"}})");
    assert(d.size() == 2 && d[0].query == "&useVdd=0&display_name=a%26b%20%3D");
    assert(d[1].query == "&useVdd=1");
}
