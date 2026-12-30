// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cerrno>
#include <cstdio>
#include <jansson.h>
#include <memory>
#include <string>
#include <sys/stat.h>

namespace switch_settings {
// settings.json is shared with the original client. Keep the same schema and
// path. The two extra names are private to a V+ save in progress.
class File {
    using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
    const std::string path, previous, pending;

    static bool absent(const std::string& file) {
        struct stat info{};
        return ::stat(file.c_str(), &info) != 0 && errno == ENOENT;
    }
    static Json read(const std::string& file) {
        Json data(json_load_file(file.c_str(), 0, nullptr), json_decref);
        if (!json_is_object(data.get())) data.reset();
        return data;
    }
    static bool complete(json_t* data) {
        return json_is_object(data) && json_is_array(json_object_get(data, "hosts")) &&
               json_is_object(json_object_get(data, "settings")) &&
               json_is_array(json_object_get(data, "mapping_layouts"));
    }
    // A crash can leave either side of a transaction beside a valid main
    // file. Keep such files for inspection instead of overwriting them.
    static bool preserve(const std::string& file) {
        struct stat info{};
        if (::stat(file.c_str(), &info) != 0) return errno == ENOENT;
        if (!S_ISREG(info.st_mode)) return false;
        for (int i = 1; i <= 8; ++i) {
            const auto saved = file + ".saved-" + std::to_string(i);
            if (absent(saved)) return std::rename(file.c_str(), saved.c_str()) == 0;
        }
        return false;
    }

  public:
    explicit File(const std::string& name)
        : path(name), previous(name + ".vplus-prev"), pending(name + ".vplus-new") {}

    // The caller owns the returned reference. A read failure must never turn
    // into a blank settings file when the options view is later destroyed.
    json_t* load(bool& writable) const {
        writable = false;
        if (!absent(path)) {
            auto data = read(path);
            writable = bool(data);
            if (!data && !absent(previous)) data = read(previous);
            return data.release();
        }
        const bool committed = !absent(previous);
        if (!committed && absent(pending)) {
            writable = true; // first launch
            return nullptr;
        }
        const auto& file = committed ? previous : pending;
        auto data = read(file);
        if (!data || (!committed && !complete(data.get()))) return nullptr;
        writable = std::rename(file.c_str(), path.c_str()) == 0;
        return data.release();
    }

    bool save(json_t* data) const {
        if (!complete(data)) return false;
        const bool existed = !absent(path);
        if (existed) {
            const auto current = read(path);
            if (!current) return false;
            if (json_equal(current.get(), data)) return true;
            if (!preserve(previous) || !preserve(pending)) return false;
        } else if (!absent(previous) || !absent(pending)) {
            return false; // recover at load time first
        }

        auto* out = std::fopen(pending.c_str(), "wbx");
        if (!out) return false;
        const bool wrote = json_dumpf(data, out, JSON_INDENT(4)) == 0 && !std::ferror(out);
        // FAT may refuse a rename over an existing destination. Only move
        // the old file after closing and verifying the entire replacement.
        if (std::fclose(out) != 0 || !wrote || !json_equal(read(pending).get(), data) ||
            (existed && std::rename(path.c_str(), previous.c_str()) != 0)) {
            std::remove(pending.c_str());
            return false;
        }
        if (std::rename(pending.c_str(), path.c_str()) != 0) {
            if (existed) std::rename(previous.c_str(), path.c_str());
            std::remove(pending.c_str());
            return false;
        }
        if (existed) std::remove(previous.c_str());
        return true;
    }
};
} // namespace switch_settings
