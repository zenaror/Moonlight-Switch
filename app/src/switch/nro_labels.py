#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Use the Switch 1 NRO's display name and credits in the staged translations."""
import json
from pathlib import Path
import sys


def update(folder, title, authors):
    source = Path(__file__).resolve().parents[3] / "resources" / "i18n"
    locales = sorted(folder.glob("*/main.json"))
    if not locales or folder.resolve() == source.resolve():
        raise ValueError("Expected the build copy of the Switch translations")
    for path in locales:
        if path.is_symlink() or path.resolve().parent.parent != folder.resolve():
            raise ValueError(f"Unexpected translation path: {path}")
        data = json.loads(path.read_text(encoding="utf-8-sig"))
        data["title"] = title
        about = data["about"]
        version = about["version"]
        if version.count("{}") != 1 or "Moonlight-Switch" not in version or "XITRIX" not in version:
            raise ValueError(f"Review the version label in {path}")
        about["version"] = version.replace("Moonlight-Switch", title).replace("XITRIX", authors)
        if path.parent.name == "pt-BR":
            about["version"] = title + " v{} por " + authors
        about["about"] = about["about"].replace("Moonlight-Switch", title, 1)
        path.write_text(json.dumps(data, ensure_ascii=False, indent=4) + "\n", encoding="utf-8")


if __name__ == "__main__":
    update(Path(sys.argv[1]), sys.argv[2], sys.argv[3])
