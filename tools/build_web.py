#!/usr/bin/env python3
"""Builds web/index.html from web/src/page.html, embedding the firmware sources
so the Firmware tab always shows the code that was tested.

Usage: python3 tools/build_web.py
"""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIRST = ["src/controller.cpp", "src/controller.h", "src/model.h", "src/config.h",
         "src/comms.cpp", "src/settings.cpp", "src/hal.h"]


def main():
    src = {}
    for sub in ("src", "sim"):
        folder = os.path.join(ROOT, "firmware", sub)
        for name in sorted(os.listdir(folder)):
            with open(os.path.join(folder, name), encoding="utf-8") as f:
                src[f"{sub}/{name}"] = f.read()
    ordered = {k: src[k] for k in FIRST if k in src}
    ordered.update({k: v for k, v in src.items() if k not in ordered})
    with open(os.path.join(ROOT, "web", "src", "page.html"), encoding="utf-8") as f:
        page = f.read()
    marker = "/*__SRC__*/"
    if page.count(marker) != 1:
        raise SystemExit("page.html must contain the source marker exactly once")
    # "</" is escaped so no source file can close the <script> element early.
    js = "const SRC=" + json.dumps(ordered).replace("</", "<\\/") + ";"
    with open(os.path.join(ROOT, "web", "index.html"), "w", encoding="utf-8") as f:
        f.write(page.replace(marker, js))
    print(f"web/index.html built with {len(ordered)} source files")


if __name__ == "__main__":
    main()
