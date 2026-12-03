#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Builds BottomlessChest.esp, stages the mod as a Data tree in build/stage and zips it."""

import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
STAGE = BUILD / "stage"
SPRIGGIT = Path(os.environ.get("BOTTOMLESS_TOOLCHAINS", Path.home() / "Projects" / ".toolchains")) / "spriggit" / "Spriggit.CLI"


def version():
    text = (ROOT / "native" / "CMakeLists.txt").read_text(encoding="utf-8")
    return re.search(r"VERSION (\d+\.\d+\.\d+)", text.split("project(", 1)[1]).group(1)


def main():
    dll = BUILD / "native" / "BottomlessChest.dll"
    if not dll.exists():
        sys.exit(f"{dll} is missing; run cmake --workflow --preset release in native/ first")

    if STAGE.exists():
        shutil.rmtree(STAGE)
    (STAGE / "SKSE" / "Plugins").mkdir(parents=True)

    subprocess.run([str(SPRIGGIT), "deserialize", "-i", str(ROOT / "plugin"), "-o", str(STAGE / "BottomlessChest.esp")], check=True)
    shutil.copy2(dll, STAGE / "SKSE" / "Plugins")
    shutil.copy2(ROOT / "SKSE" / "Plugins" / "BottomlessChest.ini", STAGE / "SKSE" / "Plugins")
    shutil.copytree(ROOT / "SKSE" / "Plugins" / "BottomlessChest", STAGE / "SKSE" / "Plugins" / "BottomlessChest")
    shutil.copytree(ROOT / "PrismaUI" / "views" / "BottomlessChest", STAGE / "PrismaUI" / "views" / "BottomlessChest")

    archive = BUILD / f"BottomlessChest-{version()}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as zf:
        for path in sorted(STAGE.rglob("*")):
            if path.is_file():
                zf.write(path, path.relative_to(STAGE).as_posix())
    print(archive)


if __name__ == "__main__":
    main()
