#!/usr/bin/env python3
"""The layouts, the presets, the editor and the touch controls of the installed program.

    run_play.py /usr/bin/seedlessds smoke.nds swap_block.so OUTPUT fake_touch.so

Like run_game.py, whose helpers it uses. The virtual display has no touch
screen: fake_touch.so says that there is one and gives its events, which come
from a pipe, to the program in place of SDL.
"""
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import run_game as base  # noqa: E402  it reads the first four arguments
from run_game import check, folder, keys, lit, picture, settings  # noqa: E402

FAKE_TOUCH = os.path.abspath(sys.argv[5])
WIDTH, HEIGHT = base.WIDTH, base.HEIGHT
# F1 to F9 are 131 to 139: F5 the touch controls, F7 swaps, F8 the second layout, F9 the next one
KEYMAP = [("s_4", "int", 137), ("s_5", "int", 138), ("s_6", "int", 135), ("s_8", "int", 139), ("_KeyMapVer", "int", 2)]
# KEYINPUT of the DS
A, B, SELECT, START, RIGHT, LEFT, UP, DOWN, R, L = (1 << i for i in range(10))
EDIT_CONTROLS, PRESETS = 6, 8  # the rows of the menu without the one for touch screens


def start(name, config, layout=None, touch=False, env=None):
    roms, home = folder(name + ".roms"), folder(name + ".home")
    path = os.path.join(roms, "Smoke (Play).nds")
    shutil.copy(base.rom, path)
    settings(home, "keymap", KEYMAP)
    settings(home, "seedless_config", config)
    if layout:
        settings(home, "ctrl_layout", layout)
    env = dict(env or {})
    pipe = os.path.join(base.output, name + ".touch")
    if touch:
        if os.path.exists(pipe):
            os.remove(pipe)
        os.mkfifo(pipe)
        env.update(LD_PRELOAD=FAKE_TOUCH, FAKE_TOUCH=pipe)
    game = base.Game(name, path, home=home, env=env)
    good = game.runs() and check(game.shared() is not None, f"{name}: the game's memory is found")
    if touch:
        game.pipe = open(pipe, "w", encoding="ascii")
    if not good:
        game.stop()
        return None
    time.sleep(1)
    game.idle = game.shared()["keys"]
    return game


def saved(game, name, file="seedless_config"):
    text = (base.read(os.path.join(game.data, "shared_prefs", file + ".xml")) or b"").decode()
    match = re.search(rf'name="{name}" value="([^"]*)"', text)
    return match.group(1) if match else None


def finger(game, kind, number, x, y):
    """in pixels of the display"""
    game.pipe.write(f"{kind} {number} {x / WIDTH:.6f} {y / HEIGHT:.6f}\n")
    game.pipe.flush()


def pressed(game):
    return game.shared()["keys"] ^ game.idle


def presses(game, want, text):
    good = game.wait_for(lambda: pressed(game) == want, 3)
    check(good, f"{game.name}: {text} ({pressed(game):#x}, wanted {want:#x})")


def areas(name, data, bright, black):
    for x, y, w, h in bright:
        share, colours = lit(data, x, y, w, h)
        check(share > 0.5 and colours > 8, f"{name}: a picture at {x},{y} {w}x{h} ({share:.0%} lit, {colours} colours)")
    for x, y, w, h in black:
        share, _ = lit(data, x, y, w, h)
        check(share == 0, f"{name}: black at {x},{y} {w}x{h} ({share:.0%} lit)")


def menus(game, number):
    return game.wait_for(lambda: game.log().count("seedlessds: menu") == number, 3)


def games(game, number):
    return game.wait_for(lambda: game.log().count("seedlessds: game\n") == number, 3)


def open_row(game, number, row):
    keys("Escape")
    check(menus(game, number), f"{game.name}: the menu opens")
    keys(*["Left"] * 20)  # the cursor stays where it was
    keys(*["Right"] * row)
    keys("Return")
    time.sleep(0.4)


SIDE = ([(0, 121, 319, 238), (321, 121, 318, 238)], [(0, 0, 640, 119), (0, 361, 640, 118)])
HALVES = ([(0, 0, 319, 100), (0, 380, 319, 100), (321, 0, 318, 100), (321, 380, 318, 100)], [])
LAYOUTS = [
    SIDE,
    ([(0, 69, 459, 342), (480, 358, 150, 112)], [(0, 0, 640, 66), (463, 70, 177, 284)]),
    # turned to the left: the upper screen is at the left side
    ([(1, 28, 317, 423), (321, 28, 317, 423)], [(0, 0, 640, 26), (0, 455, 640, 25)]),
    SIDE,
    HALVES,
]


def test_layouts():
    """The shortcuts for the next layout, the second one and the swap, and what they write."""
    game = start("layouts", [("_DualScreenPreset", "int", 0), ("_ScreenLayout2", "int", 4), ("_Unknown", "int", 5)])
    if game is None:
        return
    areas("layout 0", picture("layout-0"), *LAYOUTS[0])
    for layout in (1, 2, 3, 4, 0):
        keys("F9")
        check(game.wait_for(lambda: saved(game, "_DefaultLayout") == str(layout), 3), f"layouts: F9 saves {layout}")
        time.sleep(0.4)
        areas(f"layout {layout}", picture(f"layout-{layout}"), *LAYOUTS[layout])
    keys("F8")
    check(game.wait_for(lambda: (saved(game, "_DefaultLayout"), saved(game, "_ScreenLayout2")) == ("4", "0"), 3),
          "layouts: F8 changes the two layouts")
    time.sleep(0.4)
    areas("layouts: the second one", picture("layout-second"), *HALVES)
    keys("F7")
    check(game.wait_for(lambda: saved(game, "_ScreenSwap") == "true", 3), "layouts: F7 saves the swap")
    check(saved(game, "_Unknown") == "5", "layouts: a setting of another version stays")
    game.stop()


def test_turned():
    """An upright picture in a level window, with the two small displays and a touch."""
    game = start("turned", [("_DualScreenPreset", "int", 0), ("_RotationMode", "int", 3), ("_ShowFPS", "boolean", "true"),
                            ("_ShowScale", "boolean", "true"), ("_ControllerAlpha", "float", 1.0)], touch=True)
    if game is None:
        return
    keys("F5")  # without the controls, which are over the screens
    time.sleep(0.6)
    areas("turned", picture("turned-1-plain"), [(232, 242, 176, 236), (232, 2, 176, 236)], [(90, 0, 130, 160), (415, 0, 220, 480)])
    keys("F5")
    time.sleep(0.4)
    picture("turned-2-controls")
    finger(game, "down", 1, 45, 480 - 58)  # L, in the player's upper left
    presses(game, L, "L is where the player sees it")
    finger(game, "up", 1, 45, 480 - 58)
    presses(game, 0, "and is let go")
    keys("Escape")
    menus(game, 1)
    time.sleep(0.4)
    picture("turned-3-menu")
    game.stop()


def test_touch():
    """Several fingers, the menu button, and moving a control."""
    game = start("touch", [("_DualScreenPreset", "int", 0), ("_ExtraFuncs_0", "int", 8)], touch=True)
    if game is None:
        return
    plain = picture("touch-1-controls")
    finger(game, "down", 1, 125, 285)
    presses(game, UP, "a finger on the D-pad")
    finger(game, "down", 2, 581, 347)
    presses(game, UP | A, "and a second one on A")
    finger(game, "move", 1, 195, 285)
    presses(game, UP | RIGHT | A, "the first moves to a corner")
    picture("touch-2-held")
    finger(game, "down", 3, 400, 200)  # on the DS's own screen
    time.sleep(0.2)
    presses(game, UP | RIGHT | A, "a third on the game's screen presses nothing")
    for number, x, y in ((1, 195, 285), (2, 581, 347), (3, 400, 200)):
        finger(game, "up", number, x, y)
    presses(game, 0, "all are gone")
    # the extra button for the next layout: 50 dp, in the middle of the right side
    finger(game, "down", 1, 600, 240)
    time.sleep(0.2)
    check(saved(game, "_DefaultLayout") in (None, "0"), "touch: a function waits for the end of the touch")
    finger(game, "up", 1, 600, 240)
    check(game.wait_for(lambda: saved(game, "_DefaultLayout") == "1", 3), "touch: the extra button changes the layout")
    time.sleep(0.4)
    areas("touch: the large layout", picture("touch-3-large"), [(240, 150, 200, 50)], [])
    keys("F5")
    time.sleep(0.4)
    check(picture("touch-4-hidden") != plain, "touch: F5 hides them")
    finger(game, "down", 1, 125, 285)
    time.sleep(0.2)
    presses(game, 0, "hidden, they press nothing")
    finger(game, "up", 1, 125, 285)
    keys("F5")

    # the menu button; a finger that is down then presses nothing afterwards
    finger(game, "down", 2, 581, 347)
    presses(game, A, "A is held")
    finger(game, "down", 1, 320, 42)
    finger(game, "up", 1, 320, 42)
    check(menus(game, 1), "touch: the menu button opens the menu")
    time.sleep(0.4)
    picture("touch-5-menu")
    finger(game, "up", 2, 581, 347)
    keys("Escape")
    check(games(game, 1) and base.goes_on(game), "touch: the game goes on")
    presses(game, 0, "nothing is held after it")

    # the editor: the D-pad goes up and to the right
    open_row(game, 2, EDIT_CONTROLS)
    picture("touch-6-editor")
    finger(game, "down", 1, 100, 400)
    for step in range(11):
        finger(game, "move", 1, 100 + step * 4, 400 - step * 6)
        time.sleep(0.02)
    finger(game, "up", 1, 140, 340)
    time.sleep(0.4)
    picture("touch-7-moved")
    keys("Return")
    check(games(game, 2), "touch: Save goes back to the game")
    x, y = saved(game, "dpad_x", "ctrl_layout"), saved(game, "dpad_y", "ctrl_layout")
    check(x and y and abs(float(x) - 30) < 0.1 and abs(float(y) + 45) < 0.1, f"touch: the D-pad was moved in dp ({x}, {y})")
    presses(game, 0, "nothing is held")
    finger(game, "down", 1, 125 + 40, 285 - 60)
    presses(game, UP, "it works at its new place")
    finger(game, "up", 1, 165, 225)
    time.sleep(0.3)
    picture("touch-8-after")
    game.pipe.close()
    game.stop()


def test_edit():
    """The editor without a touch screen."""
    game = start("edit", [("_DualScreenPreset", "int", 0)],
                 layout=[("top_scale", "float", 0.5), ("background_uri", "string", "content://x"), ("other", "int", 3)])
    if game is None:
        return
    before = picture("edit-0-game")
    open_row(game, 1, EDIT_CONTROLS)
    data = picture("edit-1-open")
    check(base.share_same(before, data) < 0.9, "edit: the editor is there")
    keys(*["Down"] * 6)
    time.sleep(0.4)
    check(picture("edit-2-moved") != data, "edit: the screen moves at once")
    check(saved(game, "top_offy", "ctrl_layout") is None, "edit: and nothing is written")
    keys("Escape")
    check(games(game, 1), "edit: Escape goes back to the game")
    check(saved(game, "top_offy", "ctrl_layout") is None, "edit: still nothing is written")
    time.sleep(0.5)
    areas("edit: as it was", picture("edit-3-back"), [(162, 182, 156, 116)], [(0, 0, 640, 119), (0, 302, 318, 178)])
    open_row(game, 2, EDIT_CONTROLS)
    keys(*["Up"] * 6)
    keys("Next")  # the bottom screen
    keys(*["Right"] * 3)
    keys("Return")
    check(games(game, 2), "edit: Return saves")
    y, x = saved(game, "top_offy", "ctrl_layout"), saved(game, "bot_offx", "ctrl_layout")
    check(y and x and abs(float(y) + 16 / 480) < 1e-4 and abs(float(x) - 8 / 640) < 1e-4, f"edit: both screens moved ({y}, {x})")
    text = base.read(os.path.join(game.data, "shared_prefs/ctrl_layout.xml")).decode()
    check("content://x" in text and 'name="other" value="3"' in text and saved(game, "top_scale", "ctrl_layout") == "0.5",
          "edit: the rest of the file stays")
    game.stop()


def test_presets():
    game = start("presets", [("_DualScreenPreset", "int", 0), ("_ScreenSwap", "boolean", "true")])
    if game is None:
        return
    open_row(game, 1, PRESETS)
    picture("presets-1-off")
    keys("Down", "Return")
    want = {"_DualScreenPreset": "1", "_SingleScreen": "true", "_DefaultLayout": "4", "_ScreenSwap": "false"}
    check(game.wait_for(lambda: all(saved(game, name) in (value, None) and saved(game, name) for name, value in want.items()), 3),
          f"presets: the first one is saved ({ {name: saved(game, name) for name in want} })")
    time.sleep(0.3)
    picture("presets-2-on")
    keys("Escape", "Escape")
    check(games(game, 1), "presets: Escape goes back")
    time.sleep(0.5)
    areas("presets", picture("presets-3-game"), *HALVES)
    game.stop()


def main():
    display = subprocess.Popen(["Xvfb", base.DISPLAY, "-screen", "0", f"{WIDTH}x{HEIGHT}x24", "-nolisten", "tcp"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.environ["DISPLAY"] = base.DISPLAY
    try:
        for _ in range(100):
            if os.path.exists("/tmp/.X11-unix/X" + base.DISPLAY[1:]):
                break
            time.sleep(0.1)
        time.sleep(0.5)
        for test in (test_layouts, test_turned, test_touch, test_edit, test_presets):
            print(f"== {test.__name__}: {test.__doc__ or ''}", flush=True)
            try:
                test()
            except Exception as error:  # the next test still runs
                check(False, f"{test.__name__}: {type(error).__name__}: {error}")
    finally:
        display.terminate()
        display.wait()
    print(f"{len(base.failures)} checks FAILED" if base.failures else "all checks passed")
    for text in base.failures:
        print("   ", text)
    return bool(base.failures)


if __name__ == "__main__":
    sys.exit(main())
