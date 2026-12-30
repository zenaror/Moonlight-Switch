// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/switch/SettingsFile.hpp"
#include <cassert>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <sys/resource.h>
#include <unistd.h>

#ifdef NDEBUG
#error "This test requires assertions and its own empty working directory"
#endif

namespace fs = std::filesystem;
using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
static const char* oldDoc = R"({"hosts":[{"hostname":"A"}],"settings":{"fps":60},"mapping_layouts":[]})";
static const char* newDoc = R"({"hosts":[{"hostname":"B"}],"settings":{"fps":30},"mapping_layouts":[]})";
static const char* fragment = R"({"hosts":[)";
static int renames = 0, failAt = 0;
static bool failRollback = false;
static std::string damage;

// Reproduce FAT rename failures and a short write hidden by the stream layer.
extern "C" int __real_rename(const char*, const char*);
extern "C" int __wrap_rename(const char* from, const char* to) {
    assert(!fs::exists(to));
    if (++renames == failAt || (failRollback && renames > failAt)) {
        errno = EIO;
        return -1;
    }
    return __real_rename(from, to);
}
extern "C" int __real_fclose(FILE*);
extern "C" int __wrap_fclose(FILE* out) {
    const int status = __real_fclose(out);
    if (!damage.empty()) {
        assert(::truncate(damage.c_str(), 4) == 0);
        damage.clear();
    }
    return status;
}

static std::string bytes(const std::string& path) {
    std::ifstream f(path);
    assert(f);
    return {std::istreambuf_iterator<char>(f), {}};
}

int main(int argc, char** argv) {
    assert(argc == 2);
    auto dir = fs::path(argv[1]) / "settings-io";
    assert(fs::create_directory(dir));
    const auto path = (dir / "settings.json").string();
    const auto prev = path + ".vplus-prev", next = path + ".vplus-new";
    switch_settings::File file(path);
    bool writable = false;
    auto load = [&] { return Json(file.load(writable), json_decref); };
    Json old(json_loads(oldDoc, 0, nullptr), json_decref);
    Json data(json_loads(newDoc, 0, nullptr), json_decref);
    assert(!load() && writable);
    assert(file.save(old.get()) && json_equal(load().get(), old.get()));
    assert(writable && !fs::exists(prev) && !fs::exists(next));
    renames = 0;
    assert(file.save(old.get()) && !renames); // no write on an unchanged menu
    const auto baseline = bytes(path);
    assert(!file.save(json_object_get(data.get(), "settings")));
    assert(bytes(path) == baseline);

    // Constrain this process only. Exercise both a buffered close failure
    // and a full buffer that fails during json_dumpf().
    struct rlimit limit{};
    assert(getrlimit(RLIMIT_FSIZE, &limit) == 0);
    auto small = limit;
    small.rlim_cur = 32;
    std::signal(SIGXFSZ, SIG_IGN);
    assert(setrlimit(RLIMIT_FSIZE, &small) == 0);
    assert(!file.save(data.get()));
    assert(json_object_set_new(data.get(), "long", json_string(std::string(16384,'a').c_str())) == 0);
    assert(!file.save(data.get()));
    assert(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    assert(json_object_del(data.get(), "long") == 0);
    assert(bytes(path) == baseline && !fs::exists(next) && !fs::exists(prev));
    damage = next;
    assert(!file.save(data.get()) && damage.empty() && bytes(path) == baseline);

    for (int which : {1, 2, 3}) {
        renames = 0;
        failAt = which == 1 ? 1 : 2;
        failRollback = which == 3;
        assert(!file.save(data.get()));
        assert(!fs::exists(next));
        if (which == 3) assert(!fs::exists(path) && bytes(prev) == baseline);
        failAt = 0;
        failRollback = false;
        assert(json_equal(load().get(), old.get()) && writable);
        assert(bytes(path) == baseline && !fs::exists(prev));
    }
    // The previous committed document wins over a complete staged one.
    fs::rename(path, prev);
    std::ofstream(next) << newDoc;
    assert(!file.save(data.get()));
    assert(json_equal(load().get(), old.get()) && writable);
    assert(bytes(path) == baseline && bytes(next) == newDoc);
    std::ofstream(next + ".saved-1") << "keep";
    assert(file.save(data.get()));
    assert(bytes(next + ".saved-1") == "keep" && bytes(next + ".saved-2") == newDoc);
    assert(json_equal(load().get(), data.get()) && writable);

    // A partial or unknown document must never be replaced by defaults.
    std::ofstream(path) << fragment;
    assert(!load() && !writable && !file.save(old.get()) && bytes(path) == fragment);
    std::ofstream(prev) << oldDoc;
    assert(json_equal(load().get(), old.get()) && !writable);
    assert(!file.save(data.get()) && bytes(path) == fragment && bytes(prev) == oldDoc);
    fs::remove(path);
    fs::remove(prev);
    std::ofstream(next) << fragment;
    assert(!load() && !writable && !file.save(old.get()) && bytes(next) == fragment);
    std::ofstream(next) << "{}";
    assert(!load() && !writable && !fs::exists(path));
    std::ofstream(next) << newDoc;
    assert(json_equal(load().get(), data.get()) && writable && bytes(path) == newDoc);
    std::ofstream(prev) << oldDoc;
    assert(json_equal(load().get(), data.get()) && writable);
    assert(file.save(old.get()) && bytes(prev + ".saved-1") == oldDoc);
    assert(json_equal(load().get(), old.get()) && writable);
    for (int i = 3; i <= 8; ++i) std::ofstream(next + ".saved-" + std::to_string(i)) << "keep";
    std::ofstream(next) << newDoc;
    assert(!file.save(data.get()) && bytes(next) == newDoc && bytes(path) == baseline);
    assert(bytes(next + ".saved-1") == "keep" && bytes(next + ".saved-8") == "keep");
    fs::remove(next);
    fs::create_directory(next);
    assert(!file.save(data.get()) && fs::is_directory(next));
    assert(json_equal(load().get(), old.get()) && writable);
}
