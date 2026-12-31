#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the packaged Switch 1 metadata and each translated home and About screen."""
from collections import Counter
import json
from pathlib import Path
import re
import struct
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
TITLE = "Moonlight V+"
AUTHORS = "XITRIX & zenaror"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_overlay(romfs):
    """A missing view or a wrong widget type would break the lazy tab on first use."""
    views = ROOT / "resources/xml/views/ingame_overlay"
    required = {"aim_mode", "aim_horizontal", "aim_speed", "local_zoom", "corner",
                "north", "east", "south", "west"}
    switches = {"invert_x", "invert_y", "show_line", "rates", "received", "low", "host",
                "network", "decode", "use_wheel"}
    ui = (views / "tools_tab.xml").read_text()
    for name in ("tools_tab", "foundation_tab"):
        raw = (views / f"{name}.xml").read_bytes()
        require(raw in romfs, f"Missing or stale {name} in the NRO")
        tree = ET.fromstring(b'<layout xmlns:brls="brls">' + raw + b'</layout>')
        cells = [(e.attrib["id"], e.tag.split("}")[-1]) for e in tree.iter() if "id" in e.attrib]
        require(len(cells) == len(dict(cells)), f"Duplicate id in {name}")
        if name == "tools_tab":
            expected = dict.fromkeys(required, "SelectorCell")
            expected.update(dict.fromkeys(switches, "BooleanCell"))
            require(dict(cells) == expected, "Unexpected V+ controls")
        else:
            require(dict(cells).get("mic_gain") == "SelectorCell", "Missing TRRS gain selector")

    for path in ("views/stream_tools", "ingame_overlay_view", "settings_tab", "views/game_profile"):
        ui += (ROOT / f"app/src/{path}.cpp").read_text()
    keys = set(re.findall(r'vplus/([a-z_]+)', ui))
    for lang in ("pt-BR", "en-US"):
        strings = json.loads((ROOT / f"resources/i18n/{lang}/main.json").read_text(encoding="utf-8-sig"))
        require(keys and all(strings["vplus"].get(k) for k in keys), f"Missing V+ labels in {lang}")
        require("auto_adjust_bitrate" not in strings["settings"], f"Obsolete bitrate switch in {lang}")
        require(strings["probe"]["profile_once"] and
                strings["probe"]["profile_description"].format(540, 60, 4.5).count("540") == 1,
                f"Invalid temporary profile prompt in {lang}")
    print(f"PASS {len(required | switches)} V+ controls, TRRS gain and {len(keys)} labels in both languages")


def check(nro):
    data = nro.read_bytes()
    require(data[16:20] == b"NRO0", "Missing NRO header")
    offset, = struct.unpack_from("<I", data, 24)
    assets = data[offset:]
    require(assets[:4] == b"ASET", "Missing asset header")
    start, size, files, length = struct.unpack_from("<4Q", assets, 24)
    require(size == 0x4000 and start + size <= files and files + length <= len(assets),
            "Invalid NACP or RomFS size")
    nacp = assets[start:start + size]
    count = 0
    for slot in range(16):
        entry = nacp[slot * 768:(slot + 1) * 768]
        if not any(entry):
            continue
        name = entry[:512].split(b"\0", 1)[0].decode()
        author = entry[512:].split(b"\0", 1)[0].decode()
        require((name, author) == (TITLE, AUTHORS), f"Incorrect NACP slot {slot}")
        count += 1
    require(count > 0 and nacp[0] != 0, "Missing default NACP title")

    romfs = assets[files:files + length]
    check_overlay(romfs)
    source = ROOT / "resources" / "i18n"
    labels = Counter()
    for path in sorted(source.glob("*/main.json")):
        original = json.loads(path.read_text(encoding="utf-8-sig"))
        packed = (nro.parent / "resources" / "i18n" / path.relative_to(source)).read_bytes()
        labels[packed] += 1
        translated = json.loads(packed)
        require(translated["title"] == TITLE, f"Incorrect title in {path}")
        version = translated["about"]["version"]
        require(TITLE in version and AUTHORS in version and version.count("{}") == 1,
                f"Missing About credits or version in {path}")
        require(TITLE in translated["about"]["about"], f"Unexpected About text in {path}")
        for item in (original, translated):
            del item["title"], item["about"]["version"], item["about"]["about"]
        require(original == translated, f"Unrelated translation changed in {path}")
    require(labels and all(romfs.count(text) >= n for text, n in labels.items()),
            "Missing translated resources in the NRO")
    print(f"PASS {TITLE}, {AUTHORS}, {count} NACP entries, {sum(labels.values())} locales")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
