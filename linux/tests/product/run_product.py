#!/usr/bin/env python3
"""The whole installed program with a pad alone, as on a handheld.

    run_product.py /usr/bin/seedlessds smoke.nds swap_block.so OUTPUT fake_touch.so devices.so

devices.so makes up a pad and the keyboard of Thimsy's Dual Screen plane, and
fake_touch.so a touch screen. What counts is what the files, the game's memory
and a server on this machine have afterwards; each screen is also a picture
to look at. It uses the helpers of ../run_game.py and of the other tests.
"""
import os
import shutil
import stat
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "..", name) for name in ("", "play", "screens", "ra")]
import make_cheats  # noqa: E402
import run_game as base  # noqa: E402  it reads the first four arguments
import run_play as play  # noqa: E402  and this one the fifth
from fake_server import PASSWORD, TOKEN, USER, Server, nds_hash  # noqa: E402
from run_game import check, folder, goes_on, lit, picture, settings, share_same, stands_still  # noqa: E402

DEVICES = os.path.abspath(sys.argv[6])
WIDTH, HEIGHT = base.WIDTH, base.HEIGHT
# The letters of the menus stand where Nintendo has them: their A is SDL's "b", the right button.
IN_MENUS = {"a": "b", "b": "a", "x": "y", "y": "x"}
BUTTONS = ("a", "b", "x", "y", "back", "guide", "start", "l3", "r3", "l1", "r1", "up", "down", "left", "right")
AXES = ("leftx", "lefty", "rightx", "righty", "l2", "r2")
CHEAT = 0x02300100  # behind the ROM's results, where it writes nothing
ACHIEVEMENTS = [(1, "Any Key", 5, "d0xX300020!=0xX300020"), (2, "Not Today", 10, "0xX300008=4294967295")]
CHINESE = {"LANG": "zh_CN.UTF-8", "LC_ALL": "", "LC_MESSAGES": ""}

VIDEO, SCREENS, CONTROLS, PAD, AUDIO, SYSTEM, SAVES, ADVANCED, RETRO, LICENSES = range(10)
ROWS = ["resume", "pointer", "settings", "game settings", "save", "load", "cheats", "achievements", "leaderboards",
        "edit", "controls", "swap", "presets", "layout", "lid", "help", "reset", "exit"]


class Product:
    """The program with a pad, and ways to go through its menu."""

    def __init__(self, name, config=(), home=None, server=None, token=False, touch=False, plane=False, block=None,
                 database=None, env=None, keymap=()):
        self.name = name
        first = name.split("+")[0]
        self.roms = os.path.join(base.output, first + ".roms")
        self.path = os.path.join(self.roms, "Smoke (Pad).nds")
        self.save = os.path.join(self.roms, "Smoke (Pad).dsv")
        if home is None:
            folder(first + ".roms")
            shutil.copy(base.rom, self.path)
            home = folder(first + ".home")
            settings(home, "seedless_config", [("_DualScreenPreset", "int", 0), *config])
            if keymap:
                settings(home, "keymap", keymap)
            data = os.path.join(home, ".config/seedlessds")
            if server:
                settings(home, "ra_host_override", [("client_host", "string", server.host)])
            # off until the player turns it on, as in the app
            if server and token:
                settings(home, "ra_settings", [("enabled", "boolean", "true")])
            if token:
                with open(os.path.join(data, "ra_token"), "w", encoding="utf-8") as file:
                    file.write(f"{USER}\n{TOKEN}\n")
                os.chmod(file.name, 0o600)
            if database:
                os.makedirs(os.path.join(data, "user"))
                with open(os.path.join(data, "user/usrcheat.dat"), "wb") as file:
                    file.write(database)
        self.home = home
        self.data = os.path.join(home, ".config/seedlessds")
        self.touch, self.known, self.opened = touch, bool(server), 0
        self.plane = os.path.join(base.output, name + ".plane")
        libraries = [play.FAKE_TOUCH] * touch + [base.swap_block] * bool(block) + [DEVICES]
        env = {**(env or {}), "LD_PRELOAD": " ".join(libraries), "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS": "1",
               "FAKE_PAD": self.fifo("pad")}
        if touch:
            env["FAKE_TOUCH"] = self.fifo("touch")
        if plane:
            env["FAKE_PLANE"] = self.plane
        if block:
            env["SWAP_BLOCK"] = block
        self.game = base.Game(name, self.path, home=home, env=env)
        self.good = self.game.runs() and check(self.game.shared() is not None, f"{name}: the game's memory is found")
        self.pad_pipe = open(env["FAKE_PAD"], "w", encoding="ascii")
        self.touch_pipe = open(env["FAKE_TOUCH"], "w", encoding="ascii") if touch else None
        self.game.idle = 0
        if self.good:
            time.sleep(1)
            self.game.idle = self.game.shared()["keys"]
        if server and token:
            self.good = check(self.game.wait_for("the game is known", 15), f"{name}: the server knows the game") and self.good

    def fifo(self, end):
        path = os.path.join(base.output, f"{self.name}.{end}")
        if os.path.exists(path):
            os.remove(path)
        os.mkfifo(path)
        return path

    # --- the pad ---

    def line(self, text):
        self.pad_pipe.write(text + "\n")
        self.pad_pipe.flush()

    def hold(self, name, on=True):
        if name in AXES:
            low = -32768 if name in ("l2", "r2") else 0
            self.line(f"axis {AXES.index(name)} {32767 if on else low}")
        else:
            self.line(f"button {BUTTONS.index(name)} {int(on)}")

    def pad(self, *names):
        """Each is pressed and let go of. The letters are those of the menus."""
        for name in names:
            name = IN_MENUS.get(name, name)
            self.hold(name)
            self.hold(name, False)
        time.sleep(0.12 + 0.01 * len(names))

    def ds(self, name, want, text):
        """What the game sees while this is held, and that it ends."""
        self.hold(name)
        play.presses(self.game, want, text)
        self.hold(name, False)
        play.presses(self.game, 0, f"{name} is let go of")

    def save_in_game(self):
        """Select. The core writes the file a second later, so it is not there yet."""
        self.hold("back")
        self.game.wait_for(lambda: self.game.shared()["saved"] != 0, 3)
        self.hold("back", False)
        saved = self.game.shared()["saved"]
        check(saved and base.saved_number(self.save) != saved, f"{self.name}: the game saves ({saved})")
        return saved

    # --- the screens ---

    def menu(self, row=None):
        self.opened += 1
        self.pad("guide")
        check(self.game.wait_for(lambda: self.game.log().count("seedlessds: menu") == self.opened, 3),
              f"{self.name}: the Guide button opens the menu")
        time.sleep(0.2)
        if row is not None:
            rows = [name for name in ROWS if (self.known or name not in ("achievements", "leaderboards"))
                    and (self.touch or name != "controls")]
            self.pad(*["left"] * 20)
            self.pad(*["right"] * rows.index(row), "a")
            time.sleep(0.2)

    def category(self, number, own=False):
        """from the list of the settings; that of a game begins with "Reset to global\""""
        self.pad(*["up"] * 12)
        self.pad(*["down"] * (number + own), "a")

    def leave(self, most=6):
        """Goes back with B until the game runs."""
        for _ in range(most):
            if self.closed(0.1):
                break
            self.pad("b")
        check(self.closed() and goes_on(self.game), f"{self.name}: B goes back to the game")

    def closed(self, seconds=3):
        return self.game.wait_for(lambda: self.game.log().count("seedlessds: game\n") == self.opened, seconds)

    # --- the plane's keyboard ---

    def keyboard(self):
        """What it was opened with: its kind and text."""
        check(self.game.wait_for(lambda: os.path.exists(self.plane + ".open"), 3), f"{self.name}: the keyboard opens")
        time.sleep(0.1)
        return (base.read(self.plane + ".open") or b"").decode().split("\n")

    def answer(self, *lines):
        with open(self.plane + ".new", "w", encoding="utf-8") as file:
            file.write("\n".join(lines) + "\n")
        os.replace(self.plane + ".new", self.plane + ".answer")
        check(self.game.wait_for(lambda: not os.path.exists(self.plane + ".open"), 3), f"{self.name}: the keyboard goes")
        time.sleep(0.1)

    # --- the files ---

    def prefs(self, name="seedless_config"):
        return (base.read(os.path.join(self.data, "shared_prefs", name + ".xml")) or b"").decode()

    def saved(self, name, file="seedless_config"):
        return play.saved(self.game, name, file)

    def cheat_values(self, count=4):

        with open(f"/proc/{self.game.process.pid}/mem", "rb", buffering=0) as memory:
            memory.seek(self.game.block + 0x100)
            return struct.unpack(f"<{count}I", memory.read(4 * count))

    def stop(self):
        good = self.game.stop()
        self.pad_pipe.close()
        if self.touch_pipe:
            self.touch_pipe.close()
        log = self.game.log()
        check(TOKEN not in log and PASSWORD not in log and USER not in log, f"{self.name}: no name or token in the log")
        check(not os.path.exists(self.plane + ".open"), f"{self.name}: no keyboard is left")
        return good


class Look:
    """Pictures of screens, each of which has to be another one."""

    def __init__(self, name):
        self.name, self.number, self.seen = name, 0, {}

    def __call__(self, what, new=True):
        time.sleep(0.25)
        self.number += 1
        data = picture(f"{self.name}-{self.number:02}-{what}")
        if new:
            same = {other: share_same(data, old) for other, old in self.seen.items()}
            nearest = max(same, key=same.get, default=None)
            check(nearest is None or same[nearest] < 0.995,
                  f"{self.name}: {what} is a screen of its own" + (f" ({same[nearest]:.1%} of {nearest})" if nearest else ""))
            self.seen[what] = data
        return data


def new_server():
    return Server(nds_hash(base.rom), ACHIEVEMENTS)


def cheats():
    """A database with a folder for the game."""
    code, crc = make_cheats.key_of(base.rom)
    items = make_cheats.folder("Values", [make_cheats.cheat("First", [CHEAT, 0xCAFE1234], "Writes a number"),
                                          make_cheats.cheat("Second", [CHEAT + 4, 0xCAFE5678])])
    return make_cheats.database([(code, crc, make_cheats.record("Smoke", items))])


def test_every_screen(language="en", env=None):
    """Every screen with the pad alone, and back to the game from each."""
    server = new_server()
    run = Product("every-" + language, server=server, token=True, plane=True, database=cheats(), env=env)
    if not run.good:
        run.stop()
        server.stop()
        return
    look = Look("product-" + language)
    pad = run.pad

    look("game")
    time.sleep(10)  # the pop-ups of the start would be over the menu
    run.menu()
    pad(*["left"] * 20)
    look("menu")
    pad(*["right"] * 20)
    look("menu-end", new=False)
    pad("b")
    check(run.closed(), "every: B closes the menu")
    run.menu("resume")
    check(run.closed() and goes_on(run.game), "every: Resume does too")

    run.menu("settings")
    look("settings")
    pad(*["down"] * 12)
    look("settings-end")
    for number, name in enumerate(("video", "screens", "controls", "pad", "audio", "system", "saves", "advanced",
                                   "retroachievements")):
        run.category(number)
        look(name)
        if number == VIDEO:
            pad("a")
            look("choice")
            pad("b")
        elif number == SCREENS:
            pad("down", "a")
            look("presets-page")
            pad("b")
        elif number == PAD:
            pad("a")
            look("key-map")
            pad("a")
            look("key-capture")
            pad("b")  # the lower button, which it is already
            pad(*["down"] * 30)
            look("key-map-end")
            pad("b", "down", "a")
            look("mapping")
            pad("r1")
            look("mapping-second")
            pad("b")
        elif number == SYSTEM:
            pad("a")
            check(run.keyboard()[0] == "0", "every: a keyboard for text")
            look("nickname")
            run.answer("cancel")
            pad(*["down"] * 3, "a")
            look("birthday")
            pad("b")
        elif number == ADVANCED:
            pad(*["down"] * 10, "a")
            look("system-tools")
            pad("b", "down", "a")
            look("multiplayer")
            pad("b")
        pad(*["down"] * 30)
        look(name + "-end", new=False)
        pad("b")
    run.category(LICENSES)
    look("licenses")
    pad("a")
    look("license")
    run.leave()

    for row, more in (("game settings", None), ("save", None), ("load", None), ("cheats", None), ("achievements", None),
                      ("leaderboards", None), ("edit", None), ("presets", None), ("help", None), ("reset", None),
                      ("exit", None)):
        run.menu(row)
        look(row.replace(" ", "-"))
        if row == "save":
            pad("a")
            state = os.path.join(run.roms, "Smoke (Pad)_0.dss")
            check(run.game.wait_for(lambda: base.state_size(state) > base.STATE_BYTES, 10), "every: a state is written")
            time.sleep(3.5)  # the message is gone too
            look("save-with-one")
            pad("y")
            look("delete-question")
            pad("b")
        elif row == "cheats":
            pad("r1")
            look("own-cheats")
            pad("a")
            look("cheat-editor")
        elif row == "achievements":
            pad("a")
            look("achievement")
        elif row == "leaderboards":
            pad("a")
            check(server.wait_for("lbinfo", 1, 5), "every: a leaderboard is asked for")
            look("entries")
        elif row == "edit":
            pad("r1")
            look("edit-second")
        elif row == "help":
            pad(*["down"] * 40)
            look("help-end")
        run.leave()
    run.ds("a", play.A, "A is the game's again")
    run.ds("l2", play.L, "the trigger is L")
    run.stop()
    server.stop()


def test_chinese():
    """The same in Chinese."""
    test_every_screen("zh", CHINESE)


def above(data):
    """How much is not black over the game's picture."""
    return lit(data, 0, 0, WIDTH, 118)[0]


def test_setting():
    """A setting in the file and in the picture, at once and after a new start; one while the game runs."""
    run = Product("setting")
    if not run.good:
        run.stop()
        return
    check(above(picture("product-setting-0")) == 0, "setting: nothing is above the game's picture")
    run.menu("settings")
    run.category(VIDEO)
    run.pad(*["down"] * 13, "a")
    look = picture("product-setting-1-switch")
    check("_ShowFPS" not in run.prefs(), "setting: it is not written while the screen is open")
    run.leave()
    check(run.saved("_ShowFPS") == "true", "setting: \"Show FPS\" is in the file")
    time.sleep(0.6)
    data = picture("product-setting-2-shown")
    check(0.002 < above(data) < 0.2, f"setting: the speed is above the picture ({above(data):.2%})")
    check(look != data, "setting: and the screen is gone")

    # The format of the pictures, which the core changes while it runs
    run.menu("settings")
    run.category(VIDEO)
    run.pad(*["down"] * 9, "a")         # 16 bit
    run.pad(*["up"] * 3, "a", *["up"] * 8, "a")  # 1x
    run.leave()
    check(run.saved("_GlUse16Bit") == "true" and run.saved("_Hires3D") == "false",
          "setting: 16 bit and the DS's own resolution are in the file")
    time.sleep(0.5)
    data = picture("product-setting-3-format")
    for side, x in (("left", 0), ("right", 320)):
        share, colours = lit(data, x, 120, 320, 240)
        check(share > 0.5 and colours > 8, f"setting: the {side} screen has a picture then ({share:.0%}, {colours} colours)")
    run.stop()

    again = Product("setting+2", home=run.home)
    if again.good:
        data = picture("product-setting-4-again")
        check(0.002 < above(data) < 0.2, f"setting: the speed is there after a new start ({above(data):.2%})")
        check(lit(data, 0, 120, 320, 240)[1] > 8, "setting: with the game's picture")
    again.stop()


def test_rebind():
    """A button of the pad gets another key, from the screen to the game."""
    run = Product("rebind")
    if not run.good:
        run.stop()
        return
    run.ds("a", play.A, "the lower button is A")
    run.hold("r3")
    time.sleep(0.3)
    play.presses(run.game, 0, "the right stick is nothing")
    run.hold("r3", False)
    run.pad("r3")  # the touch pointer, which that turned on, goes again
    run.menu("settings")
    run.category(PAD)
    run.pad("a", "a")
    run.pad("r3")
    picture("product-rebind")
    check('name="k_4" value="107"' in run.prefs("keymap"), "rebind: it is in the file")
    run.pad("down", "a")
    run.pad("l2")
    check('name="k_5" value="104"' in run.prefs("keymap"), "rebind: the left trigger is, too")
    run.leave()
    run.ds("r3", play.A, "now it is A")
    run.ds("l2", play.B, "the trigger is B, and not L as well")
    run.ds("r2", play.R, "the other one is still R")
    run.hold("a")
    time.sleep(0.3)
    play.presses(run.game, 0, "and the lower button is nothing")
    run.hold("a", False)
    run.stop()
    again = Product("rebind+2", home=run.home)
    if again.good:
        again.ds("r3", play.A, "it is A after a new start too")
        # a pad that goes takes its keys with it
        again.hold("r3")
        play.presses(again.game, play.A, "it is held")
        again.line("gone")
        play.presses(again.game, 0, "the pad is gone and holds nothing")
        again.line("back")
        time.sleep(0.5)
        again.ds("r3", play.A, "a pad that comes back works")
        again.menu()
        again.line("gone")
        time.sleep(0.3)
        again.line("back")
        time.sleep(0.5)
        again.leave()
    again.stop()


def test_states():
    """Saves and loads a state from the menu, and deletes it."""
    run = Product("states-pad")
    if not run.good:
        run.stop()
        return
    game, state = run.game, os.path.join(run.roms, "Smoke (Pad)_0.dss")
    run.menu("save")
    run.pad("a")
    check(game.wait_for(lambda: base.state_size(state) > base.STATE_BYTES, 10), "states: the first slot is written")
    saved_at = game.shared()["frames9"]
    run.leave()
    time.sleep(3)
    late = game.shared()["frames9"]
    run.menu("load")
    run.pad("a")
    check(run.closed(), "states: loading goes back to the game")
    check(game.wait_for(lambda: game.shared()["frames9"] < late - 60, 5), f"states: from {late} back to {saved_at}")
    check(goes_on(game), "states: and it goes on")
    run.menu("save")
    run.pad("y", "right", "a")
    check(not os.path.exists(state), "states: it is deleted")
    run.leave()
    run.stop()


def test_failed_state():
    """A state that cannot be written: the program says so, and not that it is saved."""
    run = Product("failed-state")
    if not run.good:
        run.stop()
        return
    os.makedirs(os.path.join(run.roms, "Smoke (Pad)_0.dss"))  # in the way of the file
    run.game.wanted_error = "Cannot "  # rename it, says the core
    run.menu("save")
    run.pad("a")
    check(run.game.wait_for("the state is not written", 10), "failed: the core has given up")
    time.sleep(0.2)
    picture("product-failed-state")
    run.pad("down", "down", "a")
    state = os.path.join(run.roms, "Smoke (Pad)_4.dss")  # two in a row
    check(run.game.wait_for(lambda: base.state_size(state) > base.STATE_BYTES, 10), "failed: another slot works")
    time.sleep(0.5)
    picture("product-failed-state-then")
    check(run.game.log().count("the state is not written") == 1, "failed: and nothing is said against it")
    run.leave()
    run.stop()


def test_raw_save():
    """The kind of the save is changed while the game runs: the one the core writes goes to the card at the end."""
    log = os.path.join(base.output, "product-syncs.log")
    if os.path.exists(log):
        os.remove(log)
    run = Product("raw", env={"SYNC_LOG": log})
    if not run.good:
        run.stop()
        return
    run.menu("settings")
    run.category(SAVES)
    run.pad(*["down"] * 12, "a")
    run.leave()
    check(run.saved("_RawSavFormat") == "true", "raw: the switch is in the file")
    saved = run.save_in_game()
    run.stop()
    check(saved and base.saved_number(run.save) == saved, "raw: the core writes the file it has had since the start")
    check(not os.path.exists(run.save[:-4] + ".sav"), "raw: there is no other")
    lines = (base.read(log) or b"").decode().splitlines()
    check("main " + run.save in lines, f"raw: the program has put it on the card at the end: {lines[-4:]}")


def test_cheats():
    """A cheat of the database and one that is typed on the plane's keyboard change the game's memory."""
    run = Product("cheats", database=cheats(), plane=True)
    if not run.good:
        run.stop()
        return
    check(run.cheat_values() == (0, 0, 0, 0), "cheats: nothing is written")
    run.menu("cheats")
    run.pad("a")
    run.leave()
    check(run.cheat_values() == (0xCAFE1234, 0, 0, 0), f"cheats: the first one runs: {[hex(v) for v in run.cheat_values()]}")
    run.menu("cheats")
    run.pad("r1", "a", "a")
    run.keyboard()
    run.answer("commit", "Typed")
    run.pad("down", "a")
    run.keyboard()
    run.answer("commit", f"{CHEAT + 12:08X} 0000BEEF")
    run.pad("down", "a")
    picture("product-cheats-editor")
    run.pad("down", "a")
    picture("product-cheats-own")
    run.leave()
    check(run.cheat_values() == (0xCAFE1234, 0, 0, 0xBEEF), f"cheats: both run: {[hex(v) for v in run.cheat_values()]}")
    run.stop()


def test_layouts():
    """Each layout from the menu, and the swap."""
    run = Product("layouts-pad")
    if not run.good:
        run.stop()
        return
    first = picture("product-layout-0")
    play.areas("layout 0", first, *play.LAYOUTS[0])
    for layout in (1, 2, 3, 4, 0):
        run.menu("layout")
        check(run.closed(), "layouts: the menu closes")
        time.sleep(0.4)
        check(run.saved("_DefaultLayout") == str(layout), f"layouts: {layout} is in the file")
        play.areas(f"layout {layout}", picture(f"product-layout-{layout}"), *play.LAYOUTS[layout])
    run.menu("swap")
    check(run.closed() and run.saved("_ScreenSwap") == "true", "layouts: the swap is in the file")
    run.menu("presets")
    run.pad("down", "a")
    run.leave()
    check(run.saved("_DualScreenPreset") == "1" and run.saved("_DefaultLayout") == "4", "layouts: a preset is in the file")
    time.sleep(0.4)
    play.areas("layouts: the preset", picture("product-layout-preset"), *play.HALVES)
    run.stop()


def test_sticks():
    """What Thimsy sets on a level display: L3 swaps the screens, R3 steps between a large and a small one and two alike."""
    keymap = [("s_4", "int", 106), ("s_5", "int", 107)]
    run = Product("sticks", [("_DefaultLayout", "int", 1), ("_ScreenLayout2", "int", 0)], keymap=keymap)
    if not run.good:
        run.stop()
        return
    play.areas("sticks: at first", picture("product-sticks-0"), *play.LAYOUTS[1])
    for number, layout in enumerate((0, 1), 1):
        run.pad("r3")
        have = lambda: (run.saved("_DefaultLayout"), run.saved("_ScreenLayout2"))
        check(run.game.wait_for(lambda: have() == (str(layout), str(1 - layout)), 3), f"sticks: R3 saves {layout}: {have()}")
        time.sleep(0.4)
        play.areas(f"sticks: layout {layout}", picture(f"product-sticks-{number}"), *play.LAYOUTS[layout])
    for swap in ("true", "false"):
        run.pad("l3")
        check(run.game.wait_for(lambda: run.saved("_ScreenSwap") == swap, 3), f"sticks: L3 saves the swap, {swap}")
        time.sleep(0.4)
        play.areas(f"sticks: swap {swap}", picture(f"product-sticks-swap-{swap}"), *play.LAYOUTS[1])
    check("touch pointer" not in run.game.log(), "sticks: neither of them turns on the touch pointer")
    run.ds("up", play.UP, "the D-pad is the game's")
    run.stop()


def test_edit():
    """The touch D-pad is moved with the pad and used by touch."""
    run = Product("edit-pad", config=[("_HideControlsWithGamepad", "boolean", "false")], touch=True)
    if not run.good:
        run.stop()
        return
    run.game.pipe = run.touch_pipe
    picture("product-edit-0-game")
    play.finger(run.game, "down", 1, 125, 285)
    play.presses(run.game, play.UP, "a finger on the D-pad")
    play.finger(run.game, "up", 1, 125, 285)
    play.presses(run.game, 0, "is gone")
    play.finger(run.game, "down", 1, 125, 445)
    play.presses(run.game, play.DOWN, "one at its lower end")
    play.finger(run.game, "up", 1, 125, 445)
    play.presses(run.game, 0, "is gone")
    run.menu("edit")
    run.pad("r1", "r1", "r1")
    picture("product-edit-1-chosen")
    run.pad(*["right"] * 15)
    run.pad(*["up"] * 20)
    run.pad("y")
    picture("product-edit-2-moved")
    check(run.saved("dpad_x", "ctrl_layout") is None, "edit: nothing is written before it is saved")
    run.pad("a")
    check(run.closed() and goes_on(run.game), "edit: A saves and goes back to the game")
    values = [run.saved("dpad" + end, "ctrl_layout") for end in ("_x", "_y", "_s")]
    check(values == ["30.0", "-40.0", "1.05"], f"edit: it is moved by 30 and -40 dp and larger ({values})")
    time.sleep(0.3)
    picture("product-edit-3-after")
    play.finger(run.game, "down", 1, 125 + 40, 285 - 53)
    play.presses(run.game, play.UP, "a finger at its new place")
    play.finger(run.game, "up", 1, 165, 232)
    play.presses(run.game, 0, "is gone")
    # the lower end of the old place is free now
    play.finger(run.game, "down", 1, 125, 445)
    time.sleep(0.2)
    play.presses(run.game, 0, "the old place is nothing")
    play.finger(run.game, "up", 1, 125, 445)
    run.menu("controls")
    check(run.closed(), "edit: the controls go")
    time.sleep(0.3)
    picture("product-edit-4-hidden")
    run.stop()


def test_retroachievements():
    """Signs in with a name and a password from the settings, and unlocks."""
    server = new_server()
    run = Product("sign-in", server=server, plane=True)
    if not run.good:
        run.stop()
        server.stop()
        return
    run.known = False  # until somebody has signed in
    check(server.count("login2") == 0, "sign-in: nobody is signed in")
    run.menu("settings")
    run.category(RETRO)
    picture("product-sign-in-0")
    run.pad("a")
    check(run.keyboard()[0] == "0", "sign-in: the name is a text")
    run.answer("commit", USER)
    run.pad("down", "a")
    check(run.keyboard()[0] == "1", "sign-in: the password is one for the keyboard")
    run.answer("commit", "wrong")
    run.pad("down", "a")
    check(server.wait_for("login2", 1, 5), "sign-in: the server is asked")
    time.sleep(1)
    picture("product-sign-in-1-wrong")
    token = os.path.join(run.data, "ra_token")
    check(not os.path.exists(token), "sign-in: a wrong password gives nothing")
    run.pad(*["up"] * 5)
    run.pad("down", "a")
    check(run.keyboard()[1] == "", "sign-in: the field starts empty")
    run.answer("commit", PASSWORD)
    picture("product-sign-in-2-ready")
    run.pad("down", "a")
    check(run.game.wait_for(lambda: os.path.exists(token), 10), "sign-in: there is a token now")
    check("the game is known" not in run.game.log(), "sign-in: it is off")
    run.pad(*["up"] * 5)
    run.pad("down", "a")
    check(run.game.wait_for("the game is known", 10), "sign-in: turned on, the game is known")
    check('name="enabled" value="true"' in run.prefs("ra_settings"), "sign-in: and it stays on")
    logins = [item[1] for item in server.requests if item[0] == "login2"]
    check(logins[1].get("p") == PASSWORD, "sign-in: the server had the password")
    check(stat.S_IMODE(os.stat(token).st_mode) == 0o600 and (base.read(token) or b"").decode() == f"{USER}\n{TOKEN}\n",
          "sign-in: the token is for its owner only")
    everything = b"".join(base.read(os.path.join(place, name)) or b"" for place, _, names in os.walk(run.home) for name in names)
    check(PASSWORD.encode() not in everything, "sign-in: the password is in no file")
    time.sleep(1)
    picture("product-sign-in-3-account")
    run.leave()
    run.known = True
    time.sleep(10)  # the pop-ups of the start
    check(server.count("awardachievement") == 0, "sign-in: nothing is unlocked")
    run.ds("up", play.UP, "a key of the game")
    check(server.wait_for("awardachievement", 1, 5), "sign-in: it unlocks one")
    time.sleep(0.8)
    data = picture("product-sign-in-4-unlock")
    check(above(data) > 0.03, f"sign-in: which is shown ({above(data):.1%})")
    run.menu("achievements")
    time.sleep(0.5)
    picture("product-sign-in-5-list")
    run.leave()
    run.stop()

    again = Product("sign-in+2", home=run.home, server=server)
    if again.good:
        check(again.game.wait_for("the game is known", 15), "sign-in: the token counts after a new start")
        # and goes when the player signs out
        again.menu("settings")
        again.category(RETRO)
        again.pad("a")
        time.sleep(0.5)
        picture("product-sign-in-6-out")
        check(not os.path.exists(token), "sign-in: signing out takes it away")
        again.leave()
    again.stop()
    server.stop()


def test_end():
    """SIGTERM with each kind of screen open: the save is there, what was changed too, and the program ends with 0."""
    def switch(run):
        run.menu("settings")
        run.category(VIDEO)
        run.pad(*["down"] * 13, "a")

    def slider(run):
        run.menu("game settings")
        run.category(AUDIO, own=True)
        run.pad("down", "left")

    def database(run):
        run.menu("cheats")
        run.pad("a")

    def keyboard(run):
        run.menu("settings")
        run.category(SYSTEM)
        run.pad("a")
        run.keyboard()

    def dialog(run):
        run.menu("settings")
        run.category(SYSTEM)
        run.pad("a")
        subprocess.run(["xdotool", "type", "Abc"], check=True)

    def capture(run):
        run.menu("settings")
        run.category(PAD)
        run.pad("a", "a")

    def edit(run):
        run.menu("edit")
        run.pad(*["down"] * 5)

    def written(run):
        own = [name for name in os.listdir(os.path.join(run.data, "shared_prefs")) if name.startswith("pg")]
        return len(own) == 1 and 'name="_Volume" value="9"' in run.prefs(own[0][:-4])

    cases = {
        "menu": (lambda run: run.menu(), None),
        "settings": (switch, lambda run: run.saved("_ShowFPS") == "true"),
        "game-settings": (slider, written),
        "states": (lambda run: run.menu("save"), None),
        "cheats": (database, lambda run: sum(a != b for a, b in zip(
            cheats(), base.read(os.path.join(run.data, "user/usrcheat.dat")))) == 1),
        "keyboard": (keyboard, None),
        "dialog": (dialog, None),
        "capture": (capture, None),
        "edit": (edit, lambda run: run.saved("top_offy", "ctrl_layout") is None),
        "achievements": (lambda run: (run.menu("achievements"), run.pad("a")), None),
        "question": (lambda run: run.menu("exit"), None),
    }
    server = new_server()
    for name, (go, then) in cases.items():
        run = Product("end-" + name, server=server, token=True, plane=name != "dialog", database=cheats())
        if run.good:
            saved = run.save_in_game()
            go(run)
            check(stands_still(run.game, 0.3), f"end-{name}: a screen is open")
            picture("product-end-" + name)
            run.stop()
            check(saved and base.saved_number(run.save) == saved, f"end-{name}: the save is in the file")
            if then:
                check(then(run), f"end-{name}: what was changed is as it has to be")
        else:
            run.stop()
    server.stop()


def test_blocked():
    """Thimsy's Quick Menu over an open menu: the display takes no frame."""
    block = os.path.join(base.output, "product-block")
    run = Product("blocked-menu", block=block)
    game = run.game
    if not run.good:
        run.stop()
        return
    run.menu()
    open(block, "w", encoding="ascii").close()
    run.pad("right")
    check(game.wait_for("paused", 3), "blocked: the program notices it")
    os.remove(block)
    check(game.wait_for("goes on", 3), "blocked: and its end")
    check(stands_still(game), "blocked: the game waits for the menu")
    run.leave()
    check(goes_on(game), "blocked: then it goes on")

    # The other way round: the Quick Menu's row sends Escape and lets go.
    open(block, "w", encoding="ascii").close()
    check(game.wait_for(lambda: game.log().count("paused") == 2, 3), "blocked: it is open over the game")
    base.keys("Escape")
    os.remove(block)
    run.opened += 1
    check(game.wait_for(lambda: game.log().count("seedlessds: menu") == run.opened, 3), "blocked: Escape opens the menu after it")
    check(stands_still(game), "blocked: the game stands still")
    run.leave()

    saved = run.save_in_game()
    run.menu()
    open(block, "w", encoding="ascii").close()
    run.pad("left")
    time.sleep(0.5)
    run.stop()
    os.remove(block)
    check(saved and base.saved_number(run.save) == saved, "blocked: SIGTERM then keeps the save")


def test_blocked_touch():
    """What is touched on the Quick Menu, which reads the touch screen without taking it away."""
    block = os.path.join(base.output, "product-touch-block")
    run = Product("blocked-touch", config=[("_HideControlsWithGamepad", "boolean", "false")], touch=True, block=block)
    game = run.game
    if not run.good:
        run.stop()
        return
    game.pipe = run.touch_pipe

    def tap(x, y):
        play.finger(game, "down", 1, x, y)
        play.finger(game, "up", 1, x, y)

    def held(count):
        open(block, "w", encoding="ascii").close()
        return game.log().count("goes on") + count

    # over a screen: nothing is drawn there, so the first touch is what makes a frame
    state = os.path.join(run.roms, "Smoke (Pad)_0.dss")
    run.menu("save")
    after = held(1)
    time.sleep(0.3)
    tap(200, 146)
    check(game.wait_for(lambda: game.log().count("paused") == after, 3), "blocked-touch: the Quick Menu is noticed")
    tap(200, 146)
    play.finger(game, "down", 1, 200, 146)
    time.sleep(0.3)
    os.remove(block)
    check(game.wait_for(lambda: game.log().count("goes on") == after, 3), "blocked-touch: it is gone")
    play.finger(game, "up", 1, 200, 146)
    time.sleep(1.5)
    check(not os.path.exists(state), "blocked-touch: nothing was saved")
    check(stands_still(game, 0.3), "blocked-touch: the screen is still open")
    picture("product-blocked-touch")
    tap(200, 146)
    check(game.wait_for(lambda: base.state_size(state) > base.STATE_BYTES, 10), "blocked-touch: a touch after it saves")
    run.leave()

    # over the game: the menu button, the D-pad, and a finger that was down before
    play.finger(game, "down", 2, 125, 285)
    play.presses(game, play.UP, "a finger on the D-pad")
    after = held(1)
    check(game.wait_for(lambda: game.log().count("paused") == after, 3), "blocked-touch: the Quick Menu is open again")
    tap(320, 42)
    play.finger(game, "down", 1, 581, 347)
    time.sleep(0.2)
    os.remove(block)
    check(game.wait_for(lambda: game.log().count("goes on") == after, 3), "blocked-touch: and gone")
    time.sleep(0.5)
    play.presses(game, 0, "nothing of it reaches the game")
    check(game.log().count("seedlessds: menu") == run.opened, "blocked-touch: nor the menu button")
    play.finger(game, "up", 1, 581, 347)
    play.finger(game, "up", 2, 125, 285)
    play.finger(game, "down", 1, 581, 347)
    play.presses(game, play.A, "a new touch is the game's")
    play.finger(game, "up", 1, 581, 347)
    play.presses(game, 0, "and ends")
    run.stop()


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
        for test in (test_every_screen, test_chinese, test_setting, test_rebind, test_states, test_failed_state, test_raw_save,
                     test_cheats, test_layouts, test_sticks, test_edit, test_retroachievements, test_end, test_blocked,
                     test_blocked_touch):
            print(f"== {test.__name__}: {test.__doc__}", flush=True)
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
