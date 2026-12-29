"""Exercise the real Switch catalog callbacks, UI lifetime and retry boundary."""
from pathlib import Path
import tempfile
from connection import ROOT, method, check

def catalog_fixture():
    src = ROOT / "app/src"
    view = (src / "app_list_view.cpp").read_text()
    header = (src / "streaming/GameStreamClient.hpp").read_text()
    result = header[header.index("template <typename T> struct GSResult"):header.index("//struct Host;")]
    ui = (ROOT / "extern/borealis/library/include/borealis/core/view.hpp").read_text()
    macros = ui[ui.index("#define ASYNC_RETAIN"):ui.index("// Avoid conflicts with macro")]
    methods = "\n".join(method(view, signature) for signature in (
        "AppListView::~AppListView(", "void AppListView::blockInput(",
        "void AppListView::refreshAfter(", "bool AppListView::retryCatalogRead(",
        "void AppListView::updateAppList("))
    return macros + r"""
#include <algorithm>
#include <cassert>
#include <functional>
#include <optional>
#include <vector>
#include "switch/CatalogRetry.hpp"
#include "switch/QuitRefresh.hpp"
""" + result + r"""
struct Host { std::string hostname; };
struct AppInfo { int app_id; };
using AppInfoList = std::vector<AppInfo>;
struct GameStreamClient {
    SERVER_DATA server{};
    game::QuitRefresh quit;
    int reads = 0, lists = 0, readCode = GS_OK, listCode = GS_OK;
    static GameStreamClient& instance() { static GameStreamClient c; return c; }
    const SERVER_DATA* cachedServer(const Host&) { return &server; }
    int quitRefreshDelay(const SERVER_DATA& s) { return quit.delayMs(s); }
    void selectDisplay(const Host&, std::string) {}
    void connect(const Host&, ServerCallback<SERVER_DATA>& done) {
        ++reads;
        using R = GSResult<SERVER_DATA>;
        done(readCode ? R::failure("read", readCode) : R::success(server));
    }
    void applist(const Host&, ServerCallback<AppInfoList>& done) {
        ++lists;
        using R = GSResult<AppInfoList>;
        done(listCode ? R::failure("list", listCode) : R::success({}));
    }
};
static std::function<void()> timer;
static int blocks = 0, errors = 0;
namespace brls {
void delay(int ms, std::function<void()> f) {
    assert(!timer && blocks == 1 && ms == 500);
    timer = f;
}
}
void runTimer() {
    assert(timer && blocks == 1);
    auto f = timer;
    timer = {};
    f();
}
struct Application {
    static void blockInputs() { assert(++blocks == 1); }
    static void unblockInputs() { assert(--blocks == 0); }
    static void giveFocus(void*) {}
    static Application* getGlobalHintsUpdateEvent() { static Application app; return &app; }
    void fire() {}
};
struct Settings {
    static Settings& instance() { static Settings s; return s; }
    bool is_favorite(const Host&, int) { return false; }
};
struct Logger { static void info(const char*, int) {} };
struct AppCell {
    AppCell(const Host&, const AppInfo&, int) {}
    void setFavorite(bool) {}
};
enum class Visibility { GONE };
struct View {
    bool* deletionToken = nullptr;
    int* deletionTokenCounter = nullptr;
    virtual ~View() { if (deletionToken) *deletionToken = true; }
};
struct Widget {
    std::string title;
    bool hidden = true;
    void clearViews() {}
    void setVisibility(Visibility) {}
    void setHidden(bool v) { hidden = v; }
    void addView(AppCell* cell) { delete cell; }
};
struct AppListView : View {
    Host host;
    game::CatalogRetry catalogRetry;
    bool loading = false, inputBlocked = false;
    int listGeneration = 0, probeAction = 0, monitorAction = 0;
    Widget panel, *gridView = &panel, *loader = &panel, *hintView = &panel;
    std::optional<AppInfo> currentApp;
    void unregisterAction(int) {}
    Widget* getAppletFrameItem() { return &panel; }
    void updateAppletFrameItem() {}
    void setCurrentApp(AppInfo) {}
    void updateFavoriteAction(AppCell*, const Host&, const AppInfo&) {}
    void offerDisplays() {}
    void checkNetworkProbe(const SERVER_DATA&) {}
    void showError(std::string, std::function<void()> done) { ++errors; done(); }
    void dismiss() { assert(!blocks); }
    ~AppListView() override;
    void blockInput(bool);
    void refreshAfter(int);
    bool retryCatalogRead(int);
    void updateAppList();
};
""" + methods + r"""
int main() {
    auto& c = GameStreamClient::instance();
    auto& host = c.server;
    host.paired = host.foundationCandidate = true;
    host.address = "host.test";
    host.profileId = "paired";
    host.httpsPort = 47984;
    auto load = [&](AppListView& v) {
        c.readCode = c.listCode = GS_OK;
        errors = 0;
        v.updateAppList();
        assert(!timer && !errors && !blocks && !v.loading && v.loader->hidden);
    };
    for (bool failList : {false,true}) {
        int& code = failList ? c.listCode : c.readCode;
        {
            AppListView v;
            code = GS_TIMEOUT;
            v.updateAppList();
            assert(!timer && !blocks && errors == 1); // initial load
        }
        for (int second : {GS_OK, GS_FAILED, GS_TIMEOUT}) {
            AppListView v;
            load(v);
            int reads = c.reads, lists = c.lists;
            code = GS_TIMEOUT;
            v.updateAppList();
            v.updateAppList(); // blocked until the pending timer completes
            assert(c.reads == reads + 1 && !v.loader->hidden && !errors);
            c.readCode = GS_OK;
            c.listCode = second;
            runTimer();
            assert(!timer && !blocks && !v.loading && v.loader->hidden);
            assert(c.reads == reads + 2 && c.lists == lists + 1 + int(failList));
            assert(errors == (second != GS_OK));
            if (second == GS_OK) {
                code = GS_TIMEOUT;
                v.updateAppList();
                assert(timer); // a fresh refresh after a successful recovery
                code = GS_OK;
                runTimer();
                assert(!timer && !errors && !blocks);
            }
        }
        {
            AppListView v;
            load(v);
            code = GS_TIMEOUT;
            v.updateAppList();
            assert(timer && blocks == 1);
        }
        // A closed view cannot issue another read or retain the global input block.
        assert(!blocks);
        int reads = c.reads;
        auto abandoned = timer;
        timer = {};
        abandoned();
        assert(c.reads == reads && !blocks && !errors);
    }
    {
        AppListView v;
        load(v);
        c.readCode = GS_TIMEOUT;
        v.updateAppList();
        runTimer();
        assert(!timer && !blocks && errors == 1);
    }
    {
        AppListView v;
        load(v);
        ++host.httpsPort;
        c.listCode = GS_TIMEOUT;
        v.updateAppList();
        assert(!timer && !blocks && errors == 1);
    }
    {
        AppListView v;
        load(v);
        c.readCode = GS_CERT_MISMATCH;
        v.updateAppList();
        assert(!timer && !blocks && errors == 1);
    }
    {
        AppListView v;
        load(v);
        host.currentGame = 5;
        c.quit.begin(host);
        const int reads = c.reads;
        v.updateAppList();
        c.readCode = GS_TIMEOUT;
        runTimer();
        host.currentGame = 0;
        c.readCode = GS_OK;
        runTimer();
        assert(c.reads == reads + 3 && !timer && !blocks && !errors);
    }
}
"""

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(catalog_fixture(), Path(directory), "catalog")
