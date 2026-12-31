// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "GameProfiles.hpp"
#include "StreamPreferences.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <jansson.h>

namespace game {
namespace {
using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
constexpr size_t maxBytes = 128 * 1024;
constexpr size_t maxGames = 512, maxHosts = 32;

bool identifier(const std::string& value) {
    return !value.empty() && value.size() <= 128 && value.find('\0') == std::string::npos;
}

std::string key(const std::string& pc, int app) {
    return pc + ":" + std::to_string(app);
}

bool fileExists(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(path, error) || error;
}
}

bool Profile::valid() const {
    return (height == -1 || height == 360 || height == 480 || height == 540 ||
            height == 720 || height == 1080) &&
           (scale == 50 || scale == 75 || scale == 100) &&
           (fps == 30 || fps == 40 || fps == 60) && kbps >= 500 && kbps <= 100000 &&
           mode >= foundation::AbrMode::Off && mode <= foundation::AbrMode::LowLatency;
}

int Profile::displayHeight(int nativeHeight) const {
    return height == -1 ? (nativeHeight * scale + 50) / 100 : height;
}

std::optional<Profile> Launch::alternative(int nativeHeight) const {
    if (!profile.valid() || (nativeHeight != 720 && nativeHeight != 1080) ||
        suggestedKbps < 500 || suggestedKbps >= profile.kbps) return {};
    const int requested = profile.displayHeight(nativeHeight);
    // Approximate starting points at 60 Hz. Prefer preserving the cadence
    // down to 540p, then try 30 Hz. Never raise the original resolution,
    // frame rate or bitrate. This is a suggestion, not a decoder limit.
    struct Preset { int lines, kbps; };
    constexpr Preset presets[] = {{1080, 12000}, {720, 6000}, {540, 3500},
                                  {480, 2600}, {360, 1500}};
    for (const int hz : {profile.fps, 30}) {
        for (const auto& p : presets) {
            if (p.lines > std::min(requested, nativeHeight) ||
                (hz > 30 && p.lines < std::min(540, requested)) ||
                suggestedKbps * 60 < p.kbps * hz) continue;
            if (requested == p.lines && profile.fps == hz) return {};
            Profile value = profile;
            value.height = p.lines;
            value.scale = 100;
            value.fps = hz;
            value.kbps = suggestedKbps;
            value.mode = foundation::AbrMode::Off;
            return value;
        }
    }
    return {};
}

Profile Launch::resolve(const std::string& connectedPC, const std::string& route,
                        bool resuming, const Profile& global, int nativeHeight,
                        const switch_settings::HostOptions& options, int hostLimit) {
    if (pc != connectedPC || resuming || !profile.valid()) {
        profile = global;
        suggestedKbps = 0;
    }
    pc = connectedPC;
    auto initial = switch_settings::hostVideo(options, profile, nativeHeight, hostLimit);
    if (endpoint != route || suggestedKbps < 500 || suggestedKbps >= initial.kbps)
        suggestedKbps = 0;
    if (temporaryDisplay) {
        if (temporaryDisplay == nativeHeight) {
            auto candidate = *this;
            candidate.profile = initial;
            if (const auto value = candidate.alternative(nativeHeight)) return *value;
        }
        temporaryDisplay = 0;
        suggestedKbps = 0;
    }
    if (suggestedKbps) initial.kbps = suggestedKbps;
    return initial;
}

struct Profiles::Data {
    const std::string path, previous, temporary;
    Json root{nullptr, json_decref};
    static Json read(const std::string& file) {
        std::error_code error;
        Json doc{nullptr, json_decref};
        if (std::filesystem::file_size(file, error) > maxBytes || error) return doc;
        doc.reset(json_load_file(file.c_str(), JSON_REJECT_DUPLICATES, nullptr));
        if (json_integer_value(json_object_get(doc.get(), "version")) != 1 ||
            !json_is_object(json_object_get(doc.get(), "games")) ||
            !json_is_object(json_object_get(doc.get(), "links"))) doc.reset();
        return doc;
    }

    // Interrupted FAT renames can leave both a committed file and a staging
    // file. Preserve complete v1 leftovers without replacing existing backups.
    static void preserve(const std::string& file) {
        if (!fileExists(file) || !read(file)) return;
        for (int i = 1; i <= 8; ++i) {
            const auto saved = file + ".saved-" + std::to_string(i);
            if (fileExists(saved)) continue;
            std::rename(file.c_str(), saved.c_str());
            return;
        }
    }

    explicit Data(const std::string& directory)
        : path((std::filesystem::path(directory) / "foundation-profiles.json").string()),
          previous(path + ".bak"), temporary(path + ".tmp") {
        if (directory.empty()) return;
        if (fileExists(path)) {
            root = read(path);
        } else if (fileExists(previous) || fileExists(temporary)) {
            // Prefer the last committed document. Only recover a first write
            // from the staging file when no previous document exists.
            const auto& file = fileExists(previous) ? previous : temporary;
            auto doc = read(file);
            if (!doc || std::rename(file.c_str(), path.c_str()) != 0) return;
            root = std::move(doc);
        } else {
            root.reset(json_pack("{s:i,s:{},s:{}}", "version", 1, "games", "links"));
        }
        if (root) {
            preserve(previous);
            preserve(temporary);
        }
    }
    json_t* section(const char* name) const { return json_object_get(root.get(), name); }

    bool update(const char* name, const std::string& id, json_t* value) {
        Json entry(value, json_decref);
        auto* old = json_object_get(section(name), id.c_str());
        if (!root || !entry) return false;
        if (json_equal(old, entry.get())) return true;
        Json copy(json_copy(root.get()), json_decref);
        if (!copy) return false;
        // B64 and earlier have only games and links. Extend lazily. A
        // malformed optional section must not be overwritten on load.
        auto* original = section(name);
        if (original && !json_is_object(original)) return false;
        auto* items = original ? json_copy(original) : json_object();
        if (!items || json_object_set_new(copy.get(), name, items) != 0) return false;
        if (json_is_null(entry.get())) {
            if (json_object_del(items, id.c_str()) != 0) return false;
        } else if (json_object_set(items, id.c_str(), entry.get()) != 0) return false;
        if (json_object_size(json_object_get(copy.get(), "aim")) > maxGames ||
            json_object_size(json_object_get(copy.get(), "games")) > maxGames ||
            json_object_size(json_object_get(copy.get(), "host_abr")) > maxHosts ||
            json_object_size(json_object_get(copy.get(), "links")) > maxHosts ||
            json_dumpb(copy.get(), nullptr, 0, JSON_COMPACT) > maxBytes ||
            fileExists(temporary) || fileExists(previous)) return false;

        // FAT cannot always rename over an existing file. Recover the previous
        // complete document if power is lost between these two renames.
        auto* output = std::fopen(temporary.c_str(), "wb");
        if (!output) return false;
        const int status = json_dumpf(copy.get(), output, JSON_COMPACT);
        const bool existed = fileExists(path);
        if (std::fclose(output) != 0 || status != 0 ||
            (existed && std::rename(path.c_str(), previous.c_str()) != 0)) {
            std::remove(temporary.c_str());
            return false;
        }
        if (std::rename(temporary.c_str(), path.c_str()) != 0) {
            if (existed) std::rename(previous.c_str(), path.c_str());
            std::remove(temporary.c_str());
            return false;
        }
        root = std::move(copy);
        if (existed) std::remove(previous.c_str());
        return true;
    }
};

Profiles::Profiles(const std::string& directory) : data(new Data(directory)) {}
Profiles::~Profiles() = default;

std::optional<foundation::AbrMode> Profiles::hostAbr(const std::string& pc) const {
    if (!identifier(pc)) return {};
    auto* entry = json_object_get(data->section("host_abr"), pc.c_str());
    if (!json_is_integer(entry)) return {};
    const auto mode = json_integer_value(entry);
    if (mode < 0 || mode > int(foundation::AbrMode::LowLatency)) return {};
    return foundation::AbrMode(mode);
}

bool Profiles::saveHostAbr(const std::string& pc, foundation::AbrMode mode) {
    if (!identifier(pc) || mode < foundation::AbrMode::Off ||
        mode > foundation::AbrMode::LowLatency) return false;
    // Explicit Off also overrides old per-game presets. Keep those entries
    // intact so changing the host mode never rewrites a game's video settings.
    return data->update("host_abr", pc, json_integer(int(mode)));
}

bool Profiles::forgetHostAbr(const std::string& pc) {
    return identifier(pc) && (!hostAbr(pc) || data->update("host_abr", pc, json_null()));
}

std::optional<Profile> Profiles::find(const std::string& pc, int app) const {
    if (!identifier(pc) || app <= 0) return {};
    auto* row = json_object_get(data->section("games"), key(pc, app).c_str());
    json_int_t height, scale, fps, kbps, mode;
    int hevc, fec;
    if (json_unpack(row, "{s:I,s:I,s:I,s:I,s:b,s:I,s:b}", "height", &height, "scale", &scale,
                    "fps", &fps, "kbps", &kbps, "hevc", &hevc, "abr", &mode, "fec", &fec) ||
        height < -1 || height > 1080 || scale < 50 || scale > 100 || fps < 30 || fps > 60 ||
        kbps < 500 || kbps > 100000 || mode < 0 || mode > int(foundation::AbrMode::LowLatency))
        return {};
    Profile profile{int(height), int(scale), int(fps), int(kbps), bool(hevc),
                    hostAbr(pc).value_or(foundation::AbrMode(mode)), bool(fec)};
    if (!profile.valid()) return {};
    return profile;
}

bool Profiles::save(const std::string& pc, int app, const Profile& p) {
    if (!identifier(pc) || app <= 0 || !p.valid()) return false;
    return data->update("games", key(pc, app),
        json_pack("{s:i,s:i,s:i,s:i,s:b,s:i,s:b}", "height", p.height, "scale", p.scale,
                  "fps", p.fps, "kbps", p.kbps, "hevc", p.hevc, "abr", int(p.mode),
                  "fec", p.automaticFec));
}

bool Profiles::forget(const std::string& pc, int app) {
    return identifier(pc) && app > 0 && data->update("games", key(pc, app), json_null());
}

vplus::Aim Profiles::aim(const std::string& pc, int app) const {
    if (!identifier(pc) || app <= 0) return {};
    auto* row = json_object_get(data->section("aim"), key(pc, app).c_str());
    json_int_t mode, sensitivity, invert, axis = int(vplus::HorizontalAxis::Z);
    if (json_unpack(row, "{s:I,s:I,s:I,s?:I}", "mode", &mode, "sensitivity", &sensitivity,
                    "invert", &invert, "horizontal_axis", &axis) ||
        mode < 0 || mode > int(vplus::AimMode::Stick) || sensitivity < 50 || sensitivity > 200 ||
        invert < 0 || invert > 3 || axis < 0 || axis > int(vplus::HorizontalAxis::Y)) return {};
    const vplus::Aim value{vplus::AimMode(mode), int(sensitivity), int(invert), vplus::HorizontalAxis(axis)};
    return value.valid() ? value : vplus::Aim{};
}

bool Profiles::saveAim(const std::string& pc, int app, const vplus::Aim& value) {
    if (!identifier(pc) || app <= 0 || !value.valid()) return false;
    return data->update("aim", key(pc, app),
        json_pack("{s:i,s:i,s:i,s:i}", "mode", int(value.mode), "sensitivity", value.sensitivity,
                  "invert", value.invert, "horizontal_axis", int(value.horizontalAxis)));
}

vplus::Preferences Profiles::tools() const {
    auto* row = json_object_get(data->section("tools"), "local");
    json_int_t corner, metrics, actions[4];
    int enabled;
    if (json_unpack(row, "{s:I,s:I,s:b,s:[I,I,I,I!]}", "corner", &corner, "metrics", &metrics,
                    "wheel", &enabled, "actions", &actions[0], &actions[1], &actions[2], &actions[3]) ||
        corner < 0 || corner > 3 || metrics < 0 || metrics > vplus::allMetrics) return {};
    vplus::Preferences value{int(corner), unsigned(metrics), bool(enabled)};
    for (size_t i = 0; i < value.actions.size(); ++i) {
        if (actions[i] < 0 || actions[i] > int(vplus::Action::None)) return {};
        value.actions[i] = vplus::Action(actions[i]);
    }
    return value;
}

bool Profiles::saveTools(const vplus::Preferences& value) {
    if (!value.valid()) return false;
    const auto& a = value.actions;
    return data->update("tools", "local",
        json_pack("{s:i,s:i,s:b,s:[i,i,i,i]}", "corner", value.corner, "metrics", int(value.metrics),
                  "wheel", value.wheel, "actions", int(a[0]), int(a[1]), int(a[2]), int(a[3])));
}

bool Profiles::measured(const std::string& pc, const std::string& endpoint,
                        const foundation::ProbeResult& result, int64_t now) {
    if (!identifier(pc) || !identifier(endpoint) || now <= 0 ||
        result.status != foundation::ProbeStatus::Complete ||
        !std::isfinite(result.mbps) || result.mbps <= 0) return false;
    return data->update("links", pc, json_pack("{s:s,s:I,s:f}", "endpoint", endpoint.c_str(),
                                             "time", json_int_t(now), "mbps", result.mbps));
}

int Profiles::suggestion(const std::string& pc, const std::string& endpoint,
                         int height, int kbps, int64_t now) const {
    if (!identifier(pc) || !identifier(endpoint) || height <= 0 || height > 1080) return 0;
    auto* row = json_object_get(data->section("links"), pc.c_str());
    const char* route = nullptr;
    json_int_t when;
    double mbps;
    // V+ ignores stale tests, clock reversals and differences of 15% or less.
    if (json_unpack(row, "{s:s,s:I,s:F}", "endpoint", &route, "time", &when, "mbps", &mbps) ||
        endpoint != route || when <= 0 || now < when || now - when > 1800 ||
        !std::isfinite(mbps) || mbps <= 0) return 0;
    const foundation::ProbeResult result{foundation::ProbeStatus::Complete, mbps};
    const int suggested = int(result.startingMbps(height <= 720 ? 10 : 20) * 1000);
    return suggested >= 500 && kbps * 100LL > suggested * 115LL ? suggested : 0;
}
}
#endif
