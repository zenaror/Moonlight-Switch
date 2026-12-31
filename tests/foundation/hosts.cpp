// SPDX-License-Identifier: GPL-3.0-or-later
#include "Settings.hpp"
#include "../../app/src/streaming/switch/StreamPreferences.hpp"
#include "BoxArtManager.hpp"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <jansson.h>

using switch_settings::Option;
using Addresses = std::vector<std::string>;
namespace fs = std::filesystem;
static int removed = 0;
BoxArtManager::BoxArtManager() = default;
void BoxArtManager::remove_host(const Host&) { ++removed; }

static void routes() {
    assert(Host::normalize_address(" \tHome.TEST.:47989 ") == "home.test");
    assert(Host::normalize_address("home.test:48989") == "home.test:48989");
    assert(Host::normalize_address("192.0.2.20:00012") == "192.0.2.20:12");
    for (auto bad : {"", "  ", ":42", "host:", "host:0", "host:-1", "host:65536",
                     "host:123456789", "host:1:2", "https://host", "a..test", "a-.test",
                     "user@host", "127.1", "192.0.2.256", "01.2.3.4", "x/y", "h ost"})
        assert(Host::normalize_address(bad).empty());
    assert(Host::normalize_address(std::string(64, 'a') + ".test").empty());

    Host h;
    h.address = "192.0.2.1";
    h.remoteAddress = "home.test:47989";
    assert(h.change_address({}, "HOME.TEST") == RouteEdit::Duplicate);
    assert(h.change_address({}, "home.test:48989") == RouteEdit::Ok);
    assert(h.change_address({}, "site.test") == RouteEdit::Ok);
    assert(h.change_address("missing.test", "site2.test") == RouteEdit::Missing);
    assert(h.change_address("site.test", "home.test") == RouteEdit::Duplicate);
    assert(h.change_address("site.test", "bad:") == RouteEdit::Invalid);
    assert(h.change_address("site.test", "new.test") == RouteEdit::Ok);
    assert((h.connection_addresses("home.test:48989") ==
            Addresses{"home.test:48989", "192.0.2.1", "home.test", "new.test"}));
    auto selected = h;
    selected.sessionAddress = "home.test:48989";
    assert((selected.connection_addresses("192.0.2.1") == Addresses{"home.test:48989"}));
    assert(selected.preferred_address() == selected.sessionAddress);
    assert(h.preferred_address() == h.address);
    assert(selected.remove_address("home.test:48989") == RouteEdit::Ok);
    assert(selected.connection_addresses().empty());
    assert(selected.remove_address("home.test") == RouteEdit::Ok);
    assert(selected.remoteAddress == "new.test");
    assert(selected.remove_address("192.0.2.1") == RouteEdit::Ok);
    assert(selected.remove_address("new.test") == RouteEdit::Last);
    assert(h.saved_addresses().size() == 4);
}

static void exercise(const fs::path& dir) {
    fs::create_directories(dir);
    const auto file = dir / "settings.json";
    std::ofstream(file) << R"({
        "hosts":[
          {"hostname":"One","address":"192.0.2.1","mac":"02:00:00:00:00:01",
           "favorites":[{"name":"Game","id":7}]},
          {"hostname":"Two","address":"192.0.2.2:48989","mac":"00:00:00:00:00:00",
           "server_cert":"paired-two","stream_options":{"stream_volume":600,"keyboard_fingers":0,
            "upscaling_mode":1,"current_mapping_layout":44,"write_log":-1,"stream_stats":"bad",
            "height":960,"fps":48,"bitrate_kbps":4294977296,"automatic_fec":2,"trrs_gain_db":8,
            "touch_mode":-2,"aim_speed":115,"aim_mode":4,"aim_horizontal":true,"invert_x":-1,
            "line_metrics":64,"line_corner":4,"wheel_east":7,"wheel_enabled":2}}
        ],
        "settings":{"current_mapping_layout":1,"stream_volume":81,"keyboard_fingers":3},
        "mapping_layouts":[]
    })";
    Settings s;
    s.set_working_dir(dir.string());
    auto hosts = s.hosts();
    assert(hosts.size() == 2 && hosts[0].favorites.at(0).app_id == 7);
    auto one = hosts[0], two = hosts[1];
    for (const auto& v : two.options.values) assert(!v);
    auto different = two;
    different.serverCert = "other";
    assert(!hosts_match(two, different));
    different.serverCert.clear();
    different.address = "192.0.2.3";
    assert(!hosts_match(two, different)); // empty MAC is not a host identity
    auto edited = one;
    assert(edited.change_address({}, "home.test:47989") == RouteEdit::Ok);
    assert(edited.change_address({}, "backup.test") == RouteEdit::Ok);
    assert(s.update_routes(one, edited));
    assert(!s.update_routes(one, one)); // stale dialog
    one = edited;
    edited = two;
    assert(edited.change_address({}, "home.test:48989") == RouteEdit::Ok);
    assert(s.set_host_layout(two, 0));
    assert(!s.set_host_layout(two, 9));
    assert(s.update_routes(two, edited)); // stale host copy must not erase the layout
    two = edited;
    two.sessionAddress = two.remoteAddress;
    s.begin_host_options(two);
    assert(s.get_current_mapping_layout() == 0 && s.global_layout() == 1);
    assert(s.get_volume() == 81);
    s.initializing_options(true);
    s.set_volume(80);
    s.set_rumble_force(0.4f);
    s.initializing_options(false);
    assert(s.get_volume() == 81 && !s.host_options(two)[Option::Volume]);
    s.set_volume(36);
    s.set_keyboard_type(FULLSIZED);
    s.set_keyboard_fingers(5);
    s.set_touchscreen_mouse_mode(true);
    s.set_swap_joycon_stick_to_dpad(true);
    s.set_guide_key_options({0, {brls::BUTTON_A, brls::BUTTON_X}});
    s.set_guide_system_button(ButtonOverrideType::HOME);
    s.set_rumble_force(0.75f);
    s.set_mouse_speed_multiplier(75);
    s.set_mouse_scroll_multiplier(125);
    s.set_upscaling(true);
    s.set_dithering(true);
    s.set_dithering_strength(8);
    s.set_rcas(false);
    s.set_rcas_strength(0.75f);
    s.set_stream_stats_mode(StreamStatsMode::LINE);
    s.set_write_log(true);
    auto prefs = s.host_options(two);
    for (size_t i = size_t(Option::Bitrate); i < prefs.count; ++i) assert(!prefs.values[i]);
    prefs[Option::Fec] = 1;
    prefs[Option::Height] = 1080;
    prefs[Option::Fps] = 30;
    prefs[Option::Bitrate] = 9100;
    prefs[Option::Gain] = -6;
    prefs[Option::TouchMode] = -1;
    switch_settings::editAim(prefs, {}, {vplus::AimMode::Stick, 175, 3, vplus::HorizontalAxis::Y});
    const vplus::Preferences tools{3, vplus::Rates | vplus::Low, true,
        {vplus::Action::Mute, vplus::Action::Zoom, vplus::Action::None, vplus::Action::Mouse}};
    switch_settings::editTools(prefs, {}, tools);
    assert(!s.save_stream_options(one, prefs));
    auto invalid = prefs;
    invalid[Option::Height] = 721;
    assert(!s.save_stream_options(two, invalid));
    assert(s.save_stream_options(two, prefs));
    for (const auto& v : s.host_options(two).values) assert(v);
    s.finish_host_options();
    assert(!s.save_stream_options(two, prefs));
    assert(s.get_current_mapping_layout() == 1 && s.get_volume() == 81 && !s.upscaling());
    assert(s.get_keyboard_type() == COMPACT && !s.write_log());
    s.set_volume(60);
    s.begin_host_options(one);
    for (const auto& v : s.host_options(one).values) assert(!v);
    assert(s.get_volume() == 60 && s.get_current_mapping_layout() == 1);
    assert(s.guide_key_options().buttons.empty());
    s.finish_host_options();
    s.save();

    Settings loaded;
    loaded.set_working_dir(dir.string());
    hosts = loaded.hosts();
    assert(hosts.size() == 2 && hosts[0].saved_addresses() == one.saved_addresses());
    assert(hosts[1].remoteAddress == "home.test:48989" && hosts[1].sessionAddress.empty());
    assert(hosts[1].serverCert == "paired-two" && hosts[0].favorites.at(0).app_id == 7);
    assert(loaded.get_volume() == 60 && !loaded.upscaling());
    loaded.begin_host_options(hosts[1]);
    assert(loaded.get_current_mapping_layout() == 0 && loaded.get_volume() == 36);
    assert(loaded.get_keyboard_type() == FULLSIZED && loaded.get_keyboard_fingers() == 5);
    assert(loaded.touchscreen_mouse_mode() && loaded.swap_joycon_stick_to_dpad());
    assert(loaded.guide_key_options().buttons.size() == 2);
    assert(loaded.get_guide_system_button() == ButtonOverrideType::HOME);
    assert(loaded.get_rumble_force() == .75f && loaded.get_mouse_speed_multiplier() == 75);
    assert(loaded.get_mouse_scroll_multiplier() == 1.25f && loaded.upscaling());
    assert(loaded.dithering() && loaded.dithering_strength() == 8);
    assert(!loaded.rcas() && loaded.rcas_strength() == .75f);
    assert(loaded.stream_stats_mode() == StreamStatsMode::LINE && loaded.write_log());
    const auto local = loaded.host_options(hosts[1]);
    assert(local.values == prefs.values && loaded.host_options(two).values == local.values);
    const auto aim = switch_settings::hostAim(local, {});
    assert(aim.mode == vplus::AimMode::Stick && aim.sensitivity == 175 && aim.invert == 3);
    assert(aim.horizontalAxis == vplus::HorizontalAxis::Y);
    const auto panel = switch_settings::hostTools(local, {});
    assert(panel.actions == tools.actions && panel.wheel && panel.metrics == tools.metrics && panel.corner == 3);
    assert(switch_settings::hostTouch(local, true) == -1 && switch_settings::hostTouch(local, false) == 0);
    auto zoom = local;
    zoom[Option::TouchMode] = 3;
    assert(switch_settings::hostTouch(zoom, true) == 3 && switch_settings::hostTouch(zoom, false) == 3);
    assert(switch_settings::zoomLevels[3] == 2);
    switch_settings::editAim(zoom, aim, {});
    switch_settings::editTools(zoom, panel, {});
    assert(loaded.save_stream_options(hosts[1], zoom));
    const auto restored = switch_settings::hostAim(loaded.host_options(two), aim);
    assert(restored.mode == vplus::AimMode::Native && restored.invert == 0 && restored.sensitivity == 100);
    assert(!switch_settings::hostTools(loaded.host_options(two), tools).wheel);
    assert(loaded.reset_host_options(two, Option::Height));
    assert(!loaded.host_options(two)[Option::Height] && loaded.host_options(two)[Option::Fps] == 30);
    assert(loaded.reset_host_options(two, Option::Volume) && loaded.get_volume() == 60);
    assert(loaded.get_current_mapping_layout() == 0);
    assert(loaded.reset_host_options(two, Option::Count));
    assert(loaded.get_current_mapping_layout() == 1 && !loaded.write_log());
    loaded.finish_host_options();
    for (const auto& v : loaded.host_options(two).values) assert(!v);
    auto* layouts = loaded.get_mapping_laouts();
    layouts->push_back({"first", true, {}});
    layouts->push_back({"second", true, {}});
    assert(loaded.set_host_layout(two, 3));
    loaded.forget_layout(2);
    layouts->erase(layouts->begin()+2);
    assert(loaded.host_options(two)[Option::Layout] == 2);
    loaded.forget_layout(2);
    layouts->erase(layouts->begin()+2);
    assert(!loaded.host_options(two)[Option::Layout]);

    // A pending directory simulates an SD card write error, even as root.
    auto pending = file.string() + ".vplus-new";
    fs::create_directory(pending);
    assert(!loaded.set_host_layout(two, 0));
    assert(!loaded.host_options(two)[Option::Layout]);
    assert(!loaded.remove_host(one) && removed == 0);
    assert(!loaded.update_routes(one, two));
    loaded.begin_host_options(two);
    assert(!loaded.save_stream_options(two, prefs) && !loaded.host_options(two)[Option::Gain]);
    loaded.set_volume(42);
    loaded.save();
    assert(loaded.get_volume() == 60);
    loaded.finish_host_options();
    assert(loaded.hosts().size() == 2 && loaded.hosts()[0].address == one.address);
    fs::remove(pending);
    assert(loaded.remove_host(one) && removed == 1);
    Settings last;
    last.set_working_dir(dir.string());
    assert(last.hosts().size() == 1 && last.hosts()[0].serverCert == two.serverCert);
    assert(last.get_current_mapping_layout() == 1);
}

int main(int argc, char** argv) {
    assert(argc == 2);
    routes();
    exercise(fs::path(argv[1]) / "hosts");
}
