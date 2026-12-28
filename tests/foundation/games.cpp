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
    {
        Profiles profiles(dir);
        assert(!profiles.find("a", 1));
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
        assert(profiles.measured("a", remote, {ProbeStatus::Complete, .3}, 1020));
        assert(!profiles.suggestion("a", remote, 720, 12000, 1021));
        assert(profiles.forget("a", 1));
        assert(!profiles.find("a", 1) && profiles.find("a", 2) && profiles.find("b", 1));
        std::ofstream(file + ".tmp") << "untouched";
        assert(!profiles.save("a", 2, a) && profiles.find("a", 2)->height == 720);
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
}
