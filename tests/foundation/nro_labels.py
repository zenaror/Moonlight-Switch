#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the packaged Switch 1 metadata and each translated home and About screen."""
from collections import Counter
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
TITLE = "Moonlight V+"
AUTHORS = "XITRIX & zenaror"


def require(condition, message):
    if not condition:
        raise ValueError(message)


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
