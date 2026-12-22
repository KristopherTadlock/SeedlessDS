#!/usr/bin/env python3
"""Checks the screen layout against Thimsy's table.

    layout_test.py LAYOUT_PROGRAM seedless_layout_golden.json

The table holds the settings that Thimsy's Nano writes for each of its DS
layouts and the rectangles it expects. They go through real settings files.
"""
import json
import os
import subprocess
import sys
import tempfile


def write(path, values):
    lines = ["<?xml version='1.0' encoding='utf-8' standalone='yes' ?>", "<map>"]
    for name, value in values.items():
        kind, text = value.split(":", 1)
        if kind == "string":
            lines.append(f'    <string name="{name}">{text}</string>')
        else:
            lines.append(f'    <{kind} name="{name}" value="{text}" />')
    lines.append("</map>")
    with open(path, "w", encoding="utf-8") as file:
        file.write("\n".join(lines) + "\n")


def main():
    program, table = sys.argv[1:]
    with open(table, encoding="utf-8") as file:
        cases = json.load(file)["cases"]
    failed = 0

    def check(name, width, height, config, nudges, want):
        nonlocal failed
        with tempfile.TemporaryDirectory() as folder:
            write(os.path.join(folder, "seedless_config.xml"), config)
            if nudges is not None:
                write(os.path.join(folder, "ctrl_layout.xml"), nudges)
            out = subprocess.run([program, folder, "game", str(width), str(height)], check=True,
                                 capture_output=True, text=True).stdout
        have = [[float(v) for v in line.split()] for line in out.splitlines()]
        if any(abs(a - b) > 0.02 for h, w in zip(have, want) for a, b in zip(h, w)):
            failed += 1
            print(f"FAILED: {name}: {have}, wanted {want}")

    assert len(cases) == 24
    for case in cases:
        check(f"{case['w']}x{case['h']} {case['layout']} swap={case['swap']}", case["w"], case["h"],
              case["seedless_config"], case["ctrl_layout"], [case["top"], case["bottom"]])

    # Worked out by hand from DsGlView.rawRects() at 640x480.
    side = [[0, 120, 320, 240], [320, 120, 320, 240]]
    whole = [[0, 0, 640, 480], [0, 0, 0, 0]]
    check("no settings", 640, 480, {}, None, side)
    # The app turns itself for these; here the display does.
    for rotation in range(5):
        check(f"_RotationMode {rotation}", 640, 480, {"_RotationMode": f"int:{rotation}"}, None, side)
    # One screen needs the preset 0, as in the app without a second display.
    single = {"_SingleScreen": "boolean:true"}
    check("_DualScreenPreset missing", 640, 480, single, None, side)
    for preset in range(5):
        check(f"_DualScreenPreset {preset}", 640, 480, {**single, "_DualScreenPreset": f"int:{preset}"}, None,
              side if preset else whole)
    check("the bottom screen alone", 640, 480,
          {**single, "_DualScreenPreset": "int:0", "_ScreenSwap": "boolean:true"}, None, [whole[1], whole[0]])
    large = [[0, 67.2, 460.8, 345.6], [478.4, 356.8, 153.6, 115.2]]
    check("_DefaultLayout 1", 640, 480, {"_DefaultLayout": "int:1"}, None, large)
    check("_DefaultLayout 1, swapped", 640, 480, {"_DefaultLayout": "int:1", "_ScreenSwap": "boolean:true"}, None,
          large[::-1])
    for layout in (2, 3, 4, -1):
        check(f"_DefaultLayout {layout}", 640, 480, {"_DefaultLayout": f"int:{layout}"}, None, side)
    check("_IntegerScale", 1920, 1080, {"_IntegerScale": "boolean:true"}, None,
          [[96, 252, 768, 576], [1056, 252, 768, 576]])
    # an older file: one move for both screens
    check("screen_offx", 640, 480, {}, {"screen_scale": "float:0.5", "screen_offx": "float:0.25"},
          [[320, 180, 160, 120], [480, 180, 160, 120]])
    print("layout:", f"{failed} FAILED" if failed else "all right")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
