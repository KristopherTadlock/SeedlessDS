#!/usr/bin/env python3
"""Checks the screen layout against Thimsy's table.

    layout_test.py LAYOUT_PROGRAM seedless_layout_golden.json

The table holds the settings that Thimsy's Nano writes for each of its DS
layouts and the rectangles it expects. They go through real settings files.
Then come cases that were worked out by hand, and all layouts in many windows
against raw_rects(), which is DsGlView.rawRects() of the app's version 1.0.1
line by line.
"""
import json
import math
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


def fit_aspect(room_w, room_h, whole_numbers):
    """DsGlView.fitAspect()"""
    aspect = 256 / 192
    w, h = (room_h * aspect, room_h) if room_w / room_h > aspect else (room_w, room_w / aspect)
    if whole_numbers:
        factor = max(math.floor(w / 256), 1)
        w, h = 256 * factor, 192 * factor
    return w, h


def raw_rects(w, h, layout, whole_numbers, single):
    """DsGlView.rawRects() without a dual screen preset"""
    if single:
        if layout == 4:
            return [0, 0, w, h], None
        sw, sh = fit_aspect(w, h, whole_numbers)
        return [(w - sw) / 2, (h - sh) / 2, sw, sh], None
    if layout == 2:
        sw, sh = fit_aspect(w, h / 2, whole_numbers)
        x = (w - sw) / 2
        return [x, h / 2 - sh, sw, sh], [x, h / 2, sw, sh]
    if layout == 1:
        bw, bh = fit_aspect(w * 0.72, h, whole_numbers)
        small_w = w * 0.24
        small_h = small_w / (256 / 192)
        return [0, (h - bh) / 2, bw, bh], [w - small_w - 8, h - small_h - 8, small_w, small_h]
    if layout == 4:
        return [0, 0, w / 2, h], [w / 2, 0, w / 2, h]
    sw, sh = fit_aspect(w / 2, h, whole_numbers)
    y = (h - sh) / 2
    return [(w / 2 - sw) / 2, y, sw, sh], [w / 2 + (w / 2 - sw) / 2, y, sw, sh]


def main():
    program, table = sys.argv[1:]
    with open(table, encoding="utf-8") as file:
        cases = json.load(file)["cases"]
    failed = 0

    def run(width, height, config, nudges, points=(), env=None):
        with tempfile.TemporaryDirectory() as folder:
            write(os.path.join(folder, "seedless_config.xml"), config)
            if nudges is not None:
                write(os.path.join(folder, "ctrl_layout.xml"), nudges)
            out = subprocess.run([program, folder, "game", str(width), str(height),
                                  *(str(v) for point in points for v in point)], check=True,
                                 capture_output=True, text=True, env={**os.environ, **(env or {})}).stdout
        return [["outside"] if line == "outside" else [float(v) for v in line.split()] for line in out.splitlines()]

    def check(name, width, height, config, nudges, want):
        nonlocal failed
        have = run(width, height, config, nudges)[:2]
        if any(abs(a - b) > 0.02 for h, w in zip(have, want) for a, b in zip(h, w)):
            failed += 1
            print(f"FAILED: {name}: {have}, wanted {want}")

    assert len(cases) == 24
    for case in cases:
        check(f"{case['w']}x{case['h']} {case['layout']} swap={case['swap']}", case["w"], case["h"],
              case["seedless_config"], case["ctrl_layout"], [case["top"], case["bottom"]])
        # what the swap and the next layout make of it: the two change places,
        name, size, config = f"{case['w']}x{case['h']} {case['layout']}", (case["w"], case["h"]), case["seedless_config"]
        check(f"{name}, swapped by a button", *size, {**config, "_ScreenSwap": "boolean:true"}, case["ctrl_layout"],
              [case["bottom"], case["top"]])
        # and each other layout is as it is without Thimsy's places, but for 3, which is drawn like 0
        for layout in range(1, 5):
            config = {**config, "_DefaultLayout": f"int:{layout}"}
            check(f"{name}, _DefaultLayout {layout}", *size, config, case["ctrl_layout"],
                  [case["top"], case["bottom"]] if layout == 3 else run(*size, config, None)[:2])

    # Worked out by hand from DsGlView.rawRects() at 640x480.
    side = [[0, 120, 320, 240], [320, 120, 320, 240]]
    whole = [[0, 0, 640, 480], [0, 0, 0, 0]]
    check("no settings", 640, 480, {}, None, side)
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
    # 3 is "Integer scale", which the app draws side by side.
    for layout in (3, 5, -1):
        check(f"_DefaultLayout {layout}", 640, 480, {"_DefaultLayout": f"int:{layout}"}, None, side)
    full = {"_DefaultLayout": "int:4"}
    halves = [[0, 0, 320, 480], [320, 0, 320, 480]]
    check("_DefaultLayout 4", 640, 480, full, None, halves)
    check("_DefaultLayout 4, swapped", 640, 480, {**full, "_ScreenSwap": "boolean:true"}, None, halves[::-1])
    check("_DefaultLayout 4 with whole numbers", 640, 480, {**full, "_IntegerScale": "boolean:true"}, None, halves)
    alone = {**single, "_DualScreenPreset": "int:0"}
    check("_DefaultLayout 4, one screen", 1280, 720, {**full, **alone}, None, [[0, 0, 1280, 720], whole[1]])
    check("_DefaultLayout 0, one screen", 1280, 720, alone, None, [[160, 0, 960, 720], whole[1]])
    # what DualScreenPresets.apply() writes: without a second display the app shows both
    for preset in (1, 2):
        check(f"preset {preset}", 640, 480, {**full, **single, "_DualScreenPreset": f"int:{preset}",
                                             "_SingleScreenBottom": f"boolean:{str(preset == 2).lower()}"}, None, halves)
    check("_IntegerScale", 1920, 1080, {"_IntegerScale": "boolean:true"}, None,
          [[96, 252, 768, 576], [1056, 252, 768, 576]])
    # an older file: one move for both screens
    check("screen_offx", 640, 480, {}, {"screen_scale": "float:0.5", "screen_offx": "float:0.25"},
          [[320, 180, 160, 120], [480, 180, 160, 120]])

    # another layout's own places
    check("large_top_scale", 640, 480, {"_DefaultLayout": "int:1"}, {"top_scale": "float:0.25", "large_top_scale": "float:0.5"},
          [[160, 153.6, 230.4, 172.8], large[1]])

    # --- turned ---

    def turned(name, width, height, config, want, points=(), env=None):
        """`want`: (turn, picture's width, height), its rectangles, and for each
        screen the window's pixels of the corners top left and bottom right."""
        nonlocal failed
        lines = run(width, height, config, None, points, env)
        have = [lines[2], *lines[:2], *(line[0:2] + line[4:6] for line in lines[3:5])]
        if any(abs(a - b) > 0.02 for h, w in zip(have, want, strict=True) for a, b in zip(h, w, strict=True)):
            failed += 1
            print(f"FAILED: {name}: {have}, wanted {want}")
        return lines[5:]

    def mode(number):
        return {"_RotationMode": f"int:{number}"}

    upright = [[0, 230, 240, 180], [240, 230, 240, 180]]  # side by side in 480x640
    level = [[0, 640, 480], *side, [0, 120, 320, 360], [320, 120, 640, 360]]
    turned("_RotationMode 0", 640, 480, mode(0), level)
    turned("_RotationMode 1", 640, 480, mode(1), level)
    turned("_RotationMode 2", 640, 480, mode(2),
           [[180, 640, 480], *side, [640, 360, 320, 120], [320, 360, 0, 120]])
    turned("_RotationMode 3", 640, 480, mode(3),
           [[270, 480, 640], *upright, [230, 480, 410, 240], [230, 240, 410, 0]])
    turned("_RotationMode 4", 640, 480, mode(4),
           [[90, 480, 640], *upright, [410, 0, 230, 240], [410, 240, 230, 480]])
    tall = {"_DefaultLayout": "int:2"}
    column = [[26.667, 0, 426.667, 320], [26.667, 320, 426.667, 320]]
    left = [[270, 480, 640], *column, [0, 453.333, 320, 26.667], [320, 453.333, 640, 26.667]]
    for number in range(5):  # the vertical layout turns the display whatever the mode is
        turned(f"_DefaultLayout 2, _RotationMode {number}", 640, 480, {**tall, **mode(number)}, left)
    # an upright window is not turned for what is upright
    turned("_DefaultLayout 2, upright", 480, 640, tall,
           [[0, 480, 640], *column, [26.667, 0, 453.333, 320], [26.667, 320, 453.333, 640]])
    for number, turn in enumerate((0, 90, 270, 0, 180)):
        assert run(480, 640, mode(number), None)[2][0] == turn, number
    # a square one is both
    for number, turn in enumerate((0, 0, 180, 0, 180)):
        assert run(720, 720, mode(number), None)[2][0] == turn, number
    assert run(720, 720, tall, None)[2][0] == 0
    # Android shows an upright picture on a monitor, not one that lies on its side
    for output, turn in (("HDMI-A-1", 0), ("DP-1", 0), ("DSI-1", 270), ("eDP-1", 270), ("", 270)):
        assert run(1280, 720, tall, None, env={"THIMSY_OUTPUT": output})[2][0] == turn, output

    # --- touches: the DS's bottom screen is 256x192, turned or not ---

    def touch(name, config, points):
        nonlocal failed
        have = run(640, 480, config, None, list(points))[5:]
        if have != list(points.values()):
            failed += 1
            print(f"FAILED: touches, {name}: {have}, wanted {list(points.values())}")

    outside = ["outside"]
    touch("level", {}, {(320, 120): [0, 0], (640, 360): [255, 191], (480, 240): [127, 95], (319, 200): outside,
                        (400, 119): outside, (400, 361): outside, (160, 240): outside})
    touch("upside down", mode(2), {(320, 360): [0, 0], (0, 120): [255, 191], (160, 240): [127, 95], (321, 200): outside})
    touch("vertical", tall, {(320.01, 453.3): [0, 0], (639.99, 26.7): [254, 190], (480, 240): [127, 95],
                             (480, 454): outside, (480, 26): outside, (319, 240): outside})
    touch("the other way", mode(4), {(410, 240): [0, 0], (230, 480): [255, 191], (320, 360): [127, 95],
                                     (320, 239): outside})
    touch("the top screen alone", {**single, "_DualScreenPreset": "int:0"}, {(320, 240): outside})

    # --- everything ---

    count = 0
    for width, height in ((640, 480), (480, 640), (720, 720), (1280, 720), (1920, 1080), (750, 560), (320, 240)):
        for layout in range(5):
            for whole_numbers in (False, True):
                for swap in (False, True):
                    for one in (None, False, True):
                        config = {"_DefaultLayout": f"int:{layout}", "_DualScreenPreset": "int:0",
                                  "_IntegerScale": f"boolean:{str(whole_numbers).lower()}",
                                  "_ScreenSwap": f"boolean:{str(swap).lower()}",
                                  "_SingleScreen": f"boolean:{str(one is not None).lower()}",
                                  "_SingleScreenBottom": f"boolean:{str(bool(one)).lower()}"}
                        lines = run(width, height, config, None)
                        _, w, h = lines[2]
                        first, second = raw_rects(w, h, layout, whole_numbers, one is not None)
                        want = [first, second]
                        if second is None:
                            want = [whole[1], first] if one != swap else [first, whole[1]]
                        elif swap:
                            want = [second, first]
                        count += 1
                        if any(abs(a - b) > 0.02 for h, w in zip(lines[:2], want) for a, b in zip(h, w)):
                            failed += 1
                            print(f"FAILED: {width}x{height} {config}: {lines[:2]}, wanted {want}")
    print("layout:", count, "combinations")
    print("layout:", f"{failed} FAILED" if failed else "all right")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
