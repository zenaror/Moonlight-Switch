"""Run the actual Switch help callbacks for every supported row, without a console."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
UI = ROOT / "resources/xml"
OVERLAY = UI / "views/ingame_overlay"

# The mock has no settings or streaming API. Resolve keys after each callback
# so a stale capture or a missing translation fails in either language.
fixture = r"""
#include <cassert>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace brls {
enum class Axis { COLUMN };
enum { BUTTON_X };
std::string operator""_i18n(const char* name, size_t) { return name; }
std::string getStr(std::string key) { return key; }
struct Application { static std::map<std::string,int> getTheme() { return {}; } };
class View {
public:
    std::map<std::string,View> cells;
    std::function<bool(View*)> help;
    View* getView(const char* id) {
        auto it = cells.find(id);
        return it == cells.end() ? nullptr : &it->second;
    }
    void registerAction(std::string hint, int key, std::function<bool(View*)> cb) {
        assert(hint == "option_help/hint" && key == BUTTON_X && !help);
        help = cb;
    }
};
struct Label {
    std::string key;
    void setText(std::string text) { key = text; }
    void setTextColor(int) {}
    void setSingleLine(bool single) { assert(!single); }
    void setMargins(int,int,int,int) {}
    void setFontSize(int) {}
};
struct Box {
    explicit Box(Axis) {}
    std::vector<std::unique_ptr<Label>> labels;
    void setPadding(int,int,int,int) {}
    void addView(Label* label) { labels.emplace_back(label); }
};
struct Dialog {
    std::unique_ptr<Box> box;
    explicit Dialog(Box* b) : box(b) {}
    std::function<void()> close;
    void addButton(std::string text, std::function<void()> cb) {
        assert(text == "common/close" && !close);
        close = cb;
    }
    static inline std::unique_ptr<Dialog> shown;
    void open() { assert(!shown); shown.reset(this); }
};
}
"""

tests = r"""
#include "views/option_help.cpp"
int main() {
    using namespace brls;
    for (auto setup : {option_help::settings, option_help::options,
                       option_help::foundation, option_help::tools}) {
        View tab;
        std::string id;
        while (std::cin >> id && id != "-") tab.cells.try_emplace(id);
        setup(tab);
        for (auto& [name, cell] : tab.cells) {
            assert(cell.help && cell.help(&cell));
            auto dialog = std::move(Dialog::shown);
            assert(dialog && dialog->close && dialog->box->labels.size() == 2);
            auto& labels = dialog->box->labels;
            std::cout << name << " " << labels[0]->key << " " << labels[1]->key << "\n";
            dialog->close();
            // A footer tap passes the hint instead of the original control.
            View hint;
            assert(cell.help(&hint) && Dialog::shown);
            assert(Dialog::shown->box->labels[1]->key == labels[1]->key);
            Dialog::shown.reset();
        }
        View empty;
        setup(empty);
        assert(empty.cells.empty());
    }
}
"""


def controls(path):
    tree = ET.fromstring(b'<layout xmlns:brls="brls">' + path.read_bytes() + b'</layout>')
    # Removed by the Switch 1 constructor (HDR, Switch 2 or Apple).
    omitted = {"request_hdr", "power_profile", "upscaling_mode"}
    return [e.attrib["id"] for e in tree.iter() if "id" in e.attrib
            and not e.tag.endswith("Header") and e.attrib["id"] not in omitted]


def main():
    tabs = [controls(UI / "tabs/settings.xml"),
            controls(OVERLAY / "options_tab.xml") + ["host_layout", "restore_global"],
            controls(OVERLAY / "foundation_tab.xml"), controls(OVERLAY / "tools_tab.xml")]
    with tempfile.TemporaryDirectory() as d:
        binary = Path(d) / "help"
        (binary.parent / "borealis.hpp").write_text(fixture)
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:],
                        "-DPLATFORM_SWITCH", "-I" + d, "-Iapp/include", "-Iapp/src",
                        "-x", "c++", "-", "-o", binary], input=tests, cwd=ROOT, text=True, check=True)
        rows = subprocess.check_output([binary], text=True, input="".join(" ".join(t) + " -\n" for t in tabs))
    assert len(rows.splitlines()) == sum(map(len, tabs))
    for lang in ("pt-BR", "en-US"):
        strings = json.loads((ROOT / f"resources/i18n/{lang}/main.json").read_text(encoding="utf-8-sig"))
        assert strings["option_help"]["hint"] and strings["common"]["close"]
        assert "auto_adjust_bitrate" not in strings["settings"]
        for line in rows.splitlines():
            name, title, key = line.split()
            label = strings
            for part in title.split("/"):
                label = label[part]
            assert label and key.startswith("option_help/")
            description = strings["option_help"][key.split("/")[1]]
            assert description.strip() and "{" not in description
            if name == "rcas":
                assert "RCAS" in label and key == "option_help/rcas"
            if name == "aim_horizontal":
                assert key == "option_help/aim_horizontal" and title == "vplus/aim_horizontal"
                for axis in ("Z", "Y"):
                    assert axis in strings["vplus"]["axis_" + axis.lower()] and axis in description
            if name in ("invert_x", "invert_y"):
                assert key == "option_help/" + name and title == "vplus/" + name
                assert name[-1].upper() in label
    print(f"PASS help for {len(rows.splitlines())} rows in both languages, button and footer")


if __name__ == "__main__":
    main()
