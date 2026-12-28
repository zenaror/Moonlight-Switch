// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../foundation/AdaptiveBitrate.hpp"
#include "../../foundation/NetworkProbe.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace game {
struct Profile {
    int height = 0;  // -1 follows the current display, 0 uses global settings
    int scale = 100, fps = 0, kbps = 0;
    bool hevc = false;
    foundation::AbrMode mode = foundation::AbrMode::Off;
    bool automaticFec = false;

    bool valid() const;
    int displayHeight(int nativeHeight) const;
};

// A suggestion belongs to the tested route, never to the global settings.
struct Launch {
    std::string pc, endpoint;
    Profile profile;
    int suggestedKbps = 0;
    Profile resolve(const std::string& connectedPC, const std::string& route,
                    bool resuming, const Profile& global);
    int rememberedBitrate(int base) const { return base == suggestedKbps ? profile.kbps : base; }
};

// UI-thread only. No credentials, audio, controls or commands in this file.
class Profiles {
    struct Data;
    std::unique_ptr<Data> data;
public:
    explicit Profiles(const std::string& directory);
    ~Profiles();
    std::optional<Profile> find(const std::string& pc, int app) const;
    bool save(const std::string& pc, int app, const Profile& profile);
    bool forget(const std::string& pc, int app);
    bool measured(const std::string& pc, const std::string& endpoint,
                  const foundation::ProbeResult& result, int64_t now);
    int suggestion(const std::string& pc, const std::string& endpoint,
                   int height, int kbps, int64_t now) const;
};
Profiles& profiles();
Profile defaults();
}
