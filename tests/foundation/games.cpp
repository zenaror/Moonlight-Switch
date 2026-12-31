// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/streaming/switch/GameProfiles.hpp"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace fs = std::filesystem;
using namespace game;
using namespace foundation;

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string dir = argv[1];
    const auto file = dir + "/foundation-profiles.json";
    assert(!fs::exists(file));
    Profile a{-1, 75, 40, 6300, true, AbrMode::Quality, true};
    Profile b{720, 100, 60, 12000, false};
    assert(a.displayHeight(1080) == 810 && a.displayHeight(720) == 540);
    assert(b.displayHeight(1080) == 720);
    const std::string local = "https://pc.local:47984";
    const std::string remote = "https://example.test:47984";
    const ProbeResult good{ProbeStatus::Complete, 80};
    const Launch selected{"a", local, b, 10000};
    Launch choice = selected;
    assert(choice.resolve("a", local, false, a).kbps == 10000);
    assert(choice.rememberedBitrate(10000) == 12000 && choice.rememberedBitrate(8000) == 8000);
    choice = selected;
    assert(choice.resolve("a", remote, false, a).kbps == 12000 && !choice.suggestedKbps);
    choice = selected;
    assert(choice.resolve("b", local, false, a).height == -1 && !choice.suggestedKbps);
    choice = selected;
    assert(choice.resolve("a", local, true, a).kbps == 6300 && !choice.suggestedKbps);
    // A weak-link preset is bound to this launch, display and measured route.
    Profile native{-1, 100, 60, 16000, true, AbrMode::Balanced, true};
    Launch limited{"a", local, native, 6500, 1080};
    assert(!limited.alternative(720)); // bitrate alone is sufficient
    assert(!limited.alternative(0) && !limited.alternative(2160));
    choice = limited;
    auto once = choice.resolve("a", local, false, b, 1080);
    assert(once.height == 720 && once.fps == 60 && once.kbps == 6500);
    assert(once.hevc && once.automaticFec && once.mode == AbrMode::Off);
    assert(choice.temporaryDisplay && choice.profile.height == -1 && choice.profile.kbps == 16000);
    for (int change = 0; change < 4; ++change) {
        choice = limited;
        const auto regular = choice.resolve(change == 0 ? "b" : "a", change == 1 ? remote : local,
                                            change == 2, b, change == 3 ? 720 : 1080);
        assert(!choice.temporaryDisplay && !choice.suggestedKbps);
        assert(regular.kbps == (change == 0 || change == 2 ? b.kbps : native.kbps));
    }
    choice = limited;
    choice.suggestedKbps = 2000;
    assert(choice.alternative(720)->height == 540 && choice.alternative(720)->fps == 30);
    choice.suggestedKbps = 500;
    assert(!choice.alternative(720));
    for (int height : {-1, 360, 480, 540, 720, 1080})
        for (int fps : {30, 40, 60}) for (int screen : {720, 1080})
            for (int rate = 500; rate <= 16500; rate += 500) {
                choice.profile.height = height;
                choice.profile.fps = fps;
                choice.suggestedKbps = rate;
                if (auto preset = choice.alternative(screen)) {
                    assert(preset->valid() && preset->height <= screen && preset->fps <= fps);
                    assert(preset->height <= choice.profile.displayHeight(screen));
                    assert(preset->kbps == rate && preset->kbps < choice.profile.kbps);
                }
            }
    {
        Profiles profiles(dir);
        assert(!profiles.find("a", 1));
        assert(!profiles.tools().wheel && profiles.aim("a", 1).mode == vplus::AimMode::Native);
        assert(!profiles.save("", 1, a));
        assert(!profiles.save("a", 0, a));
        assert(!profiles.save("a", 1, {}));
        for (auto bad : {Profile{2160,100,60,500}, Profile{-1,200,60,500},
                         Profile{1080,100,120,500}, Profile{720,100,30,499},
                         Profile{720,100,30,100001}, Profile{720,100,30,500,true,AbrMode(27)}})
            assert(!profiles.save("a", 1, bad));
        assert(!fs::exists(file));
        assert(profiles.save("a", 1, a) && profiles.save("b", 1, b));
        assert(profiles.save("a", 2, b));
        assert(profiles.saveAim("a", 2, {vplus::AimMode::Stick, 125, 1, vplus::HorizontalAxis::Y}));
        assert(profiles.saveAim("a", 3, {vplus::AimMode::Mouse, 75, 2}));
        assert(!profiles.saveAim("a", 2, {vplus::AimMode::Stick, 125, 1, vplus::HorizontalAxis(2)}));
        assert(!profiles.saveAim("", 1, {}) && !profiles.saveAim("a", 0, {}));
        assert(!profiles.saveAim("a", 2, {vplus::AimMode::Mouse, 130, 0}));
        vplus::Preferences prefs{3, vplus::Low | vplus::Rates, true};
        prefs.actions[1] = vplus::Action::Mute;
        assert(profiles.saveTools(prefs));
        prefs.actions[3] = vplus::Action(99);
        assert(!profiles.saveTools(prefs));
        assert(profiles.measured("a", local, good, 1000));
        assert(!profiles.measured("a", local, {}, 1100));
        assert(!profiles.measured("a", local, {ProbeStatus::Complete, NAN}, 1100));
    }
    {
        Profiles profiles(dir);
        auto p = profiles.find("a", 1);
        assert(p && p->height == -1 && p->fps == 40 && p->scale == 75 && p->kbps == 6300);
        assert(p->mode == AbrMode::Quality && p->automaticFec && p->hevc);
        assert(!profiles.find("b", 2));
        assert(profiles.aim("b", 2).mode == vplus::AimMode::Native);
        assert(profiles.aim("a", 1).mode == vplus::AimMode::Native);
        assert(profiles.aim("a", 2).mode == vplus::AimMode::Stick);
        assert(profiles.aim("a", 2).sensitivity == 125 && profiles.aim("a", 2).invert == 1);
        assert(profiles.aim("a", 2).horizontalAxis == vplus::HorizontalAxis::Y);
        assert(profiles.aim("a", 3).horizontalAxis == vplus::HorizontalAxis::Z);
        assert(profiles.aim("b", 2).horizontalAxis == vplus::HorizontalAxis::Z);
        const auto prefs = profiles.tools();
        assert(prefs.wheel && prefs.actions[1] == vplus::Action::Mute && prefs.corner == 3);
        assert(prefs.metrics == (vplus::Low | vplus::Rates));
        assert(!profiles.find("a", 2)->hevc && profiles.find("b", 1)->kbps == 12000);
        assert(profiles.suggestion("a", local, 720, 11500, 1010) == 0);
        assert(profiles.suggestion("a", local, 720, 11501, 1000) == 10000);
        assert(profiles.suggestion("a", local, 720, 12000, 2800) == 10000);
        assert(profiles.suggestion("a", local, 1080, 12000, 1010) == 0);
        assert(profiles.suggestion("a", local, 1080, 24000, 1010) == 20000);
        for (auto time : {0, 999, 2801}) assert(!profiles.suggestion("a", local, 720, 12000, time));
        assert(!profiles.suggestion("b", local, 720, 12000, 1010));
        assert(!profiles.suggestion("a", remote, 720, 12000, 1010));
        assert(profiles.measured("a", remote, {ProbeStatus::Complete, 10}, 1010));
        assert(profiles.suggestion("a", remote, 1080, 12000, 1011) == 6500);
        assert(!profiles.suggestion("a", local, 1080, 24000, 1011));
        assert(profiles.measured("a", remote, {ProbeStatus::Complete, 4.8}, 1012));
        const int rate = profiles.suggestion("a", remote, 1080, 10094, 1013);
        assert(rate == 3000);
        Profile saved{-1, 100, 60, 10094, true};
        Launch slower{"a", remote, saved, rate, 1080};
        auto temporary = slower.resolve("a", remote, false, saved, 1080);
        assert(temporary.height == 720 && temporary.fps == 30 && temporary.kbps == rate);
        assert(temporary.hevc && temporary.mode == AbrMode::Off);
        assert(slower.rememberedBitrate(temporary.kbps) == saved.kbps);
        assert(slower.profile.height == -1 && slower.profile.fps == 60);
        assert(profiles.measured("a", remote, {ProbeStatus::Complete, .3}, 1020));
        assert(!profiles.suggestion("a", remote, 720, 12000, 1021));
        assert(profiles.forget("a", 1));
        assert(!profiles.find("a", 1) && profiles.find("a", 2) && profiles.find("b", 1));
        std::ofstream(file + ".tmp") << "untouched";
        assert(!profiles.save("a", 2, a) && profiles.find("a", 2)->height == 720);
        assert(!profiles.saveHostAbr("a", AbrMode::Balanced) && !profiles.hostAbr("a"));
        assert(fs::file_size(file + ".tmp") == 9);
        fs::remove(file + ".tmp");
    }
    fs::rename(file, file + ".bak");
    assert(Profiles(dir).find("b", 1) && fs::exists(file));
    // Power loss after moving the old file aside but before the final rename.
    fs::copy_file(file, file + ".tmp");
    fs::rename(file, file + ".bak");
    {
        Profiles recovered(dir);
        assert(recovered.find("a", 2)->height == 720);
        assert(recovered.save("a", 2, a));
        assert(fs::is_regular_file(file + ".tmp.saved-1"));
    }
    // The final rename won, but removing the backup was interrupted.
    fs::copy_file(file + ".tmp.saved-1", file + ".bak");
    std::ofstream(file + ".bak.saved-1") << "untouched";
    {
        Profiles recovered(dir);
        assert(recovered.find("a", 2)->height == -1);
        assert(recovered.save("a", 2, b));
        assert(fs::file_size(file + ".bak.saved-1") == 9);
        assert(fs::is_regular_file(file + ".bak.saved-2"));
    }
    // An interrupted first write can leave a complete staging file alone.
    fs::rename(file, file + ".tmp");
    assert(Profiles(dir).find("a", 2)->height == 720 && fs::is_regular_file(file));
    std::ofstream(file + ".tmp") << "untouched";
    {
        Profiles recovered(dir);
        assert(recovered.find("a", 2) && !recovered.save("a", 2, a));
        assert(fs::file_size(file + ".tmp") == 9);
    }
    fs::remove(file + ".tmp");
    for (const std::string& invalid : std::vector<std::string>{
             "{", R"({"version":2,"games":{},"links":{}})",
             R"({"version":1,"games":{},"links":{},"games":{}})", std::string(140000, 'x')}) {
        std::ofstream(file) << invalid;
        Profiles profiles(dir);
        assert(!profiles.save("a", 2, b) && !profiles.find("a", 2));
        std::ifstream data(file);
        assert(std::string(std::istreambuf_iterator<char>(data), {}) == invalid);
    }
    std::ofstream(file) << R"({"version":1,"links":{},"games":{"a:2":{"height":4294968016,)"
                           R"("scale":100,"fps":60,"kbps":500,"hevc":false,"abr":1,"fec":false}}})";
    assert(!Profiles(dir).find("a", 2));
    std::ofstream(file) << R"({"version":1,"links":{},"games":{},"tools":{"local":{"corner":4294967299,)"
                          R"("metrics":0,"wheel":true,"actions":[1,1,1,1]}},"aim":{"a:2":{"mode":4294967297,)"
                          R"("sensitivity":100,"invert":0}}})";
    assert(!Profiles(dir).tools().wheel);
    assert(Profiles(dir).aim("a", 2).mode == vplus::AimMode::Native);
    // Old profiles don't specify the axis. Retain all existing settings.
    std::ofstream(file) << R"({"version":1,"games":{},"links":{},"aim":{)"
                           R"("a:2":{"mode":1,"sensitivity":150,"invert":3},)"
                           R"("a:3":{"mode":1,"sensitivity":100,"invert":0,"horizontal_axis":4294967297}}})";
    Profiles legacy(dir);
    auto aim = legacy.aim("a", 2);
    assert(aim.mode == vplus::AimMode::Mouse && aim.sensitivity == 150 && aim.invert == 3);
    assert(aim.horizontalAxis == vplus::HorizontalAxis::Z);
    assert(legacy.aim("a", 3).mode == vplus::AimMode::Native);
    aim.horizontalAxis = vplus::HorizontalAxis::Y;
    assert(legacy.saveAim("a", 2, aim));
    auto saved = Profiles(dir).aim("a", 2);
    assert(saved.horizontalAxis == vplus::HorizontalAxis::Y && saved.mode == aim.mode);
    assert(saved.sensitivity == aim.sensitivity && saved.invert == aim.invert);
    assert(!legacy.hostAbr("a"));
    assert(!legacy.saveHostAbr("", AbrMode::Off));
    assert(!legacy.saveHostAbr("a", AbrMode(-1)) && !legacy.saveHostAbr("a", AbrMode(4)));
    assert(legacy.saveHostAbr("a", AbrMode::LowLatency));
    assert(Profiles(dir).hostAbr("a") == AbrMode::LowLatency);
    assert(legacy.saveHostAbr("b", AbrMode::Off));
    assert(legacy.forgetHostAbr("a") && !legacy.hostAbr("a"));
    assert(legacy.forgetHostAbr("a") && !legacy.forgetHostAbr(""));
    assert(Profiles(dir).hostAbr("b") == AbrMode::Off && !Profiles(dir).hostAbr("a"));
    assert(Profiles(dir).aim("a", 2).invert == 3);
    std::ofstream(file) << R"({"version":1,"games":{},"links":{},"host_abr":{"a":4294967297,"b":true,"c":-1}})";
    Profiles corrupt(dir);
    assert(!corrupt.hostAbr("a") && !corrupt.hostAbr("b") && !corrupt.hostAbr("c"));
    std::ofstream(file) << R"({"version":1,"games":{},"links":{},"host_abr":[]})";
    assert(!Profiles(dir).saveHostAbr("a", AbrMode::Balanced));
}
