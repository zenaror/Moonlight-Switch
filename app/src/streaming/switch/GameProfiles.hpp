// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../foundation/AdaptiveBitrate.hpp"
#include "../../foundation/NetworkProbe.hpp"
#include "../../switch/HostOptions.hpp"
#include "StreamTools.hpp"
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
    // A non-zero display binds a one-session preset to the screen on
    // which it was offered. Keep the original profile for all other cases.
    int temporaryDisplay = 0;
    std::optional<Profile> alternative(int nativeHeight) const;
    Profile resolve(const std::string& connectedPC, const std::string& route,
                    bool resuming, const Profile& global, int nativeHeight = 0,
                    const switch_settings::HostOptions& options = {}, int hostLimit = 0);
    int rememberedBitrate(int base) const { return base == suggestedKbps ? profile.kbps : base; }
};

// UI-thread only. Keep optional local controls separate from video profiles.
// Never persist microphone state, credentials, commands or captured data.
class Profiles {
    struct Data;
    std::unique_ptr<Data> data;
public:
    explicit Profiles(const std::string& directory);
    ~Profiles();
    std::optional<Profile> find(const std::string& pc, int app) const;
    bool save(const std::string& pc, int app, const Profile& profile);
    bool forget(const std::string& pc, int app);
    std::optional<foundation::AbrMode> hostAbr(const std::string& pc) const;
    bool saveHostAbr(const std::string& pc, foundation::AbrMode mode);
    bool forgetHostAbr(const std::string& pc);
    vplus::Aim aim(const std::string& pc, int app) const;
    bool saveAim(const std::string& pc, int app, const vplus::Aim& aim);
    vplus::Preferences tools() const;
    bool saveTools(const vplus::Preferences& tools);
    bool measured(const std::string& pc, const std::string& endpoint,
                  const foundation::ProbeResult& result, int64_t now);
    int suggestion(const std::string& pc, const std::string& endpoint,
                   int height, int kbps, int64_t now) const;
};
Profiles& profiles();
Profile defaults();
}
