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
    assert(!d[0].primary && !d[1].primary);
    auto screens = parseDisplays(R"({"status_code":200,"displays":[
        {"device_id":"pc","friendly_name":"Desktop","is_primary":true},
        {"device_id":"","display_name":"HDMI 1","is_primary":"true"}]})");
    assert(screens.size() == 2 && screens[0].primary && !screens[1].primary);
    assert(screens[0].query == "&useVdd=0&display_name=pc");
    assert(screens[1].query == "&useVdd=0&display_name=HDMI%201");
}
