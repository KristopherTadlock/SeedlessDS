#!/usr/bin/env python3
"""Uses the screens of ui/screens in the installed program, with the keys.

    run_screens.py /usr/bin/seedlessds smoke.nds swap_block.so OUTPUT

What counts is what is in the files afterwards and what the game does; the
pictures are to look at. It works as ../run_game.py does and needs the same.
"""
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import make_cheats  # noqa: E402
import run_game  # noqa: E402
from run_game import check, folder, goes_on, keys, picture, read, settings, share_same  # noqa: E402

RESUME, POINTER, SETTINGS, GAME_SETTINGS, SAVE_STATE, LOAD_STATE, CHEATS = range(7)
VIDEO, SCREENS, CONTROLS, PAD, AUDIO = range(5)
CHEAT_PLACE = 0x100  # behind the ROM's results, where it writes nothing
CHEAT_ADDRESS = 0x02300000 + CHEAT_PLACE


class Screens:
    """The game with ways to go through the menu."""

    def __init__(self, name, home=None, env=None, values=(), database=None):
        self.name = name
        self.roms = os.path.join(run_game.output, name.split("-")[0] + ".roms")
        self.path = os.path.join(self.roms, "Smoke (Screens).nds")
        if home is None:
            folder(os.path.basename(self.roms))
            shutil.copy(run_game.rom, self.path)
            home = folder(name.split("-")[0] + ".home")
            settings(home, "seedless_config", values)
            if database:
                os.makedirs(os.path.join(home, ".config/seedlessds/user"))
                with open(os.path.join(home, ".config/seedlessds/user/usrcheat.dat"), "wb") as file:
                    file.write(database)
        self.home = home
        self.game = run_game.Game(name, self.path, home=home, env=env)
        self.data = self.game.data
        self.opened = 0
        self.good = self.game.runs() and check(self.game.shared() is not None, f"{name}: the game's memory is found")
        time.sleep(1)

    def prefs(self, name):
        return (read(os.path.join(self.data, "shared_prefs", name + ".xml")) or b"").decode("utf-8")

    def user(self, name):
        return read(os.path.join(self.data, "user", name)) or b""

    def menu(self, row):
        self.opened += 1
        keys("Escape")
        check(self.game.wait_for(lambda: self.game.log().count("seedlessds: menu") == self.opened, 3),
              f"{self.name}: the menu opens")
        time.sleep(0.3)
        self.press("Left", 20)
        self.press("Right", row)
        self.press("Return")

    def closed(self):
        return self.game.wait_for(lambda: self.game.log().count("seedlessds: game\n") == self.opened, 5)

    def press(self, key, times=1):
        if times:
            keys(*[key] * times)
        time.sleep(0.15)

    def type(self, text):
        """In the row with the cursor."""
        self.press("Return")
        subprocess.run(["xdotool", "type", "--delay", "15", text], check=True)
        time.sleep(0.2)
        self.press("Return")

    def cheat_values(self, count=4):
        """What the codes have written."""
        self.game.shared()
        with open(f"/proc/{self.game.process.pid}/mem", "rb", buffering=0) as memory:
            memory.seek(self.game.block + CHEAT_PLACE)
            return struct.unpack(f"<{count}I", memory.read(4 * count))


def test_settings():
    """Global settings and those of the game: the files, and the display at once."""
    run = Screens("settings", values=[("_DualScreenPreset", "int", 0)])
    game = run.game
    if not run.good:
        game.stop()
        return
    before = picture("screens-settings-0-game")
    run.menu(SETTINGS)
    picture("screens-settings-1-all")
    run.press("Right", AUDIO)
    run.press("Return")
    run.press("Return")         # sound off
    run.press("Down")
    run.press("Left", 2)        # volume 8
    picture("screens-settings-2-audio")
    check("_SoundEnabled" not in run.prefs("seedless_config"), "settings: nothing is written while the screen is open")
    run.press("Escape")
    run.press("Left", AUDIO - SCREENS)
    run.press("Return")
    run.press("Down", 7)        # Single screen
    run.press("Return")
    picture("screens-settings-3-choice")
    run.press("Down")
    run.press("Return")
    run.press("Escape", 3)
    check(run.closed(), "settings: the menu is closed")
    config = run.prefs("seedless_config")
    for line in ('<boolean name="_SoundEnabled" value="false" />', '<int name="_Volume" value="8" />',
                 '<boolean name="_SingleScreen" value="true" />', '<boolean name="_SingleScreenBottom" value="false" />',
                 '<int name="_DualScreenPreset" value="0" />'):
        check(line in config, f"settings: {line}")
    check(goes_on(game), "settings: the game goes on")
    after = picture("screens-settings-4-game")
    same = share_same(before, after)
    check(same < 0.7, f"settings: one screen is shown alone at once ({same:.0%} the same)")

    # The game's own: only what is different, and the others stay.
    run.menu(GAME_SETTINGS)
    picture("screens-settings-5-game-settings")
    run.press("Right", SCREENS)
    run.press("Return")
    run.press("Down", 7)
    run.press("Return")
    run.press("Up")             # Off
    run.press("Return")
    run.press("Escape", 3)
    check(run.closed(), "settings: the menu is closed")
    own = [path for path in glob.glob(os.path.join(run.data, "shared_prefs", "pg*.xml"))]
    text = read(own[0]).decode("utf-8") if own else ""
    check(len(own) == 1 and '<boolean name="_HasPerGame" value="true" />' in text
          and '<boolean name="_SingleScreen" value="false" />' in text, f"settings: the game has its own: {own}")
    check(run.prefs("seedless_config") == config, "settings: the global ones are as they were")
    time.sleep(0.5)
    same = share_same(before, picture("screens-settings-6-game"))
    check(same > 0.4, f"settings: both screens are there again ({same:.0%} the same)")

    # and back to the global ones
    run.menu(GAME_SETTINGS)
    run.press("Up")
    picture("screens-settings-7-reset")
    run.press("Return")
    picture("screens-settings-8-question")
    run.press("Right")
    run.press("Return")
    run.press("Escape")
    check(run.closed(), "settings: only the menu was left")
    text = read(own[0]).decode("utf-8") if own and os.path.exists(own[0]) else ""
    check('"_HasPerGame" value="true"' not in text, "settings: the game's own are gone")
    game.stop()


def test_states():
    run = Screens("states")
    game = run.game
    if not run.good:
        game.stop()
        return
    state = os.path.join(run.roms, "Smoke (Screens)_2.dss")
    run.menu(SAVE_STATE)
    picture("screens-states-0-empty")
    run.press("Down")
    before = picture("screens-states-1-selected")
    run.press("Return")
    check(game.wait_for(lambda: run_game.state_size(state) > run_game.STATE_BYTES, 10), "states: slot 3 is written")
    saved_at = game.shared()["frames9"]
    time.sleep(4)               # the message is gone too
    after = picture("screens-states-2-saved")
    # the third slot is the left one of the second row
    above_hints = run_game.WIDTH * 400 * 3
    changed = [i for i in range(0, above_hints, 3) if before[i:i + 3] != after[i:i + 3]]
    columns = {i // 3 % run_game.WIDTH for i in changed}
    colours = len({after[i:i + 3] for i in changed})
    check(bool(changed) and max(columns) < 330 and colours > 30,
          f"states: it has a picture ({len(changed)} dots, {colours} colours, to x {max(columns, default=0)})")
    run.press("Escape", 2)
    check(run.closed() and goes_on(game), "states: the game goes on")
    time.sleep(2)
    late = game.shared()["frames9"]
    run.menu(LOAD_STATE)
    run.press("Return")         # the first slot is empty
    check(game.log().count("seedlessds: game\n") < run.opened, "states: an empty slot is not loaded")
    run.press("Down")
    picture("screens-states-3-load")
    run.press("Return")
    check(run.closed(), "states: loading closes the menu")
    check(game.wait_for(lambda: game.shared()["frames9"] < late - 60, 5),
          f"states: the game is back at {saved_at} from {late}")
    check(goes_on(game), "states: and goes on")

    run.menu(SAVE_STATE)
    run.press("Down")
    run.press("Delete")
    picture("screens-states-4-delete")
    run.press("Return")         # Cancel
    check(os.path.exists(state), "states: it stays when that is cancelled")
    run.press("Delete")
    run.press("Right")
    run.press("Return")
    check(not os.path.exists(state), "states: it is deleted")
    picture("screens-states-5-deleted")
    game.stop()


def test_key_map():
    run = Screens("keys")
    game = run.game
    if not run.good:
        game.stop()
        return

    def presses(key):
        idle = game.shared()["keys"]
        subprocess.run(["xdotool", "keydown", key], check=True)
        seen = game.wait_for(lambda: game.shared()["keys"] != idle, 1.5)
        subprocess.run(["xdotool", "keyup", key], check=True)
        game.wait_for(lambda: game.shared()["keys"] == idle, 2)
        return seen

    check(not presses("F9"), "keys: F9 is no key of the DS")
    run.menu(SETTINGS)
    run.press("Right", PAD)
    run.press("Return")
    run.press("Return")
    picture("screens-keys-0-list")
    run.press("Return")
    picture("screens-keys-1-capture")
    run.press("F9")
    picture("screens-keys-2-set")
    keymap = run.prefs("keymap")
    check('<int name="k_4" value="139" />' in keymap, f"keys: it is A in the file: {keymap!r}")
    run.press("Escape", 4)
    check(run.closed() and goes_on(game), "keys: the game goes on")
    check(presses("F9"), "keys: F9 is A of the DS now")
    game.stop()


def test_database():
    """The toggle of a cheat: at once, and in the file for the next start."""
    code, crc = make_cheats.key_of(run_game.rom)
    first = [make_cheats.folder("Values", [
        make_cheats.cheat("First", [CHEAT_ADDRESS, 0xCAFE1234], "Writes a number"),
        make_cheats.cheat("Second", [CHEAT_ADDRESS + 4, 0xCAFE5678])]),
        make_cheats.folder("One of them", [make_cheats.cheat("Three", [CHEAT_ADDRESS + 8, 3]),
                                           make_cheats.cheat("Four", [CHEAT_ADDRESS + 8, 4])], only_one=True)]
    items = [item for part in first for item in part]
    other = make_cheats.record("Another", [make_cheats.cheat("No", [CHEAT_ADDRESS, 1], enabled=True)])
    data = make_cheats.database([(code, crc, make_cheats.record("Smoke", items)), (b"AAAA", 1, other),
                                 (code, crc ^ 1, other), (b"ZZZZ", 2, other)])
    run = Screens("database", database=data)
    game = run.game
    if not run.good:
        game.stop()
        return
    check(run.cheat_values() == (0, 0, 0, 0), f"database: no cheat runs: {run.cheat_values()}")
    run.menu(CHEATS)
    run.press("Return")
    run.press("Down", 2)
    run.press("Return")         # Three
    run.press("Down")
    run.press("Return")         # Four, so not Three
    picture("screens-database-0")
    run.press("Escape", 2)
    check(run.closed() and goes_on(game), "database: the game goes on")
    check(run.cheat_values() == (0xCAFE1234, 0, 4, 0), f"database: they run at once: {run.cheat_values()}")
    game.stop()
    now = run.user("usrcheat.dat")
    changed = [i for i in range(len(data)) if i < len(now) and data[i] != now[i]]
    check(len(now) == len(data) and len(changed) == 2 and all(now[i] == 1 for i in changed),
          f"database: only the two switches are changed in the file: {changed}")

    again = Screens("database-2", home=run.home)
    if again.good:
        check(again.cheat_values() == (0xCAFE1234, 0, 4, 0), f"database: and after a new start: {again.cheat_values()}")
        again.menu(CHEATS)
        again.press("Return")
        again.press("Escape", 2)
        again.closed()
    again.game.stop()
    check(sum(a != b for a, b in zip(data, again.user("usrcheat.dat"))) == 1, "database: one is off again in the file")


def test_large_database():
    """Thousands of games and of cheats with Japanese and Chinese names."""
    code, crc = make_cheats.key_of(run_game.rom)
    items = []
    for number in range(150):
        items += make_cheats.folder(f"フォルダ 文件夹 {number}", [
            make_cheats.cheat(f"{'所持金最大' if i % 2 else '无限生命'} {number * 40 + i}",
                              [CHEAT_ADDRESS + 12, number * 40 + i + 1] * (1 + i % 20),
                              "持っているお金が最大になります" if i % 5 == 0 else "") for i in range(40)])
    other = make_cheats.record("別のゲーム", [make_cheats.cheat("経験値", [CHEAT_ADDRESS, 1] * 200)] * 20)
    games = [(b"A%03X" % number, number, other) for number in range(3000) if b"A%03X" % number != code]
    data = make_cheats.database([(code, crc, make_cheats.record("Smoke", items)), *games])
    print(f"         {len(data) / 1e6:.0f} MB")
    run = Screens("large", database=data, env={"LANG": "zh_CN.UTF-8", "LC_ALL": "", "LC_MESSAGES": ""})
    game = run.game
    if not run.good:
        game.stop()
        return
    before = run_game.memory(game)
    run.menu(CHEATS)
    picture("screens-large-0")
    used = run_game.processor_time(game)
    keys(*["Right"] * 50)
    time.sleep(0.5)
    used = run_game.processor_time(game) - used
    picture("screens-large-1-fifty-pages")
    check(used < 5, f"large: fifty pages take {used:.2f} s of the processor")
    print(f"         {before} kB before, {run_game.memory(game)} kB with the list")
    for _ in range(40):
        keys(*["Right"] * 50)
    time.sleep(1)
    picture("screens-large-2-end")
    run.press("Return")
    run.press("Escape", 2)
    check(run.closed() and goes_on(game), "large: the game goes on")
    check(run.cheat_values()[3] == 6000, f"large: the last cheat runs: {run.cheat_values()}")
    game.stop()


def test_custom():
    """The user's own cheats, without a database; one of several is deleted."""
    run = Screens("custom")
    game = run.game
    if not run.good:
        game.stop()
        return
    file = "cheats/Smoke (Screens).cht"
    run.menu(CHEATS)
    run.press("Next")           # the tab
    picture("screens-custom-0-none")

    def add(name, code, enabled):
        run.press("Down", 5)
        run.press("Return")
        run.type(name)
        run.press("Down")
        run.type(code)          # and stays in the row for the next line
        run.press("Down")
        if enabled:
            run.press("Return")
        if name == "One":
            picture("screens-custom-1-editor")
        run.press("Down")
        run.press("Return")

    add("One", f"{CHEAT_ADDRESS:08X} 1111AAAA", True)
    add("Two", f"{CHEAT_ADDRESS + 4:08x} 2222bbbb", False)
    add("Three", f"{CHEAT_ADDRESS + 8:08X} 3333CCCC {CHEAT_ADDRESS + 12:08X} 5", True)
    picture("screens-custom-2-three")

    def cheats():
        text = run.user(file).decode("utf-8")
        return re.sub(r"\n+", "\n", text).strip().split("\n")

    one = ["[One]+", "02300100 1111AAAA"]
    rest = ["[Two]", "02300104 2222BBBB", "[Three]+", "02300108 3333CCCC", "0230010C 00000005"]
    check(cheats() == one + rest, f"custom: they are in the file: {cheats()}")
    run.press("Escape", 2)
    check(run.closed() and goes_on(game), "custom: the game goes on")
    want = (0x1111AAAA, 0, 0x3333CCCC, 5)
    check(run.cheat_values() == want, f"custom: they run at once: {[hex(v) for v in run.cheat_values()]}")

    # Without the first one the others keep their switches.
    run.menu(CHEATS)
    run.press("Next")
    run.press("Return")
    picture("screens-custom-3-edit")
    run.press("Down", 2)
    run.press("Return")
    check(cheats() == rest, f"custom: the first one is deleted: {cheats()}")
    picture("screens-custom-4-two")
    run.press("Return")         # Two: on
    run.press("Return")
    run.press("Down")
    run.press("Return")
    rest[0] = "[Two]+"
    check(cheats() == rest, f"custom: the second one is on: {cheats()}")
    run.press("Escape", 2)
    run.closed()
    goes_on(game)
    check(run.cheat_values()[1] == 0x2222BBBB, f"custom: and runs: {[hex(v) for v in run.cheat_values()]}")
    game.stop()

    again = Screens("custom-2", home=run.home)
    if again.good:
        want = (0, 0x2222BBBB, 0x3333CCCC, 5)
        check(again.cheat_values() == want, f"custom: after a new start: {[hex(v) for v in again.cheat_values()]}")
    again.game.stop()


def test_pictures():
    """Each screen once, in both languages, to look at."""
    for language, env in (("en", None), ("zh", {"LANG": "zh_CN.UTF-8", "LC_ALL": "", "LC_MESSAGES": ""})):
        run = Screens(f"look{language}", env=env)
        if not run.good:
            run.game.stop()
            continue
        run.menu(SETTINGS)
        for number in range(8):
            run.press("Left", 12)
            run.press("Right", number)
            run.press("Return")
            picture(f"screens-look-{language}-{number}")
            run.press("Escape")
        run.press("Left", 12)
        run.press("Right", 9)
        run.press("Return")
        picture(f"screens-look-{language}-licenses")
        run.press("Return")
        picture(f"screens-look-{language}-license")
        run.press("Escape", 2)
        run.press("Left", 9 - PAD)
        run.press("Return")
        run.press("Down")
        run.press("Return")
        picture(f"screens-look-{language}-mapping")
        run.press("Escape", 2)
        run.press("Right", 7 - PAD)
        run.press("Return")
        run.press("Down", 10)
        run.press("Return")
        picture(f"screens-look-{language}-tools")
        run.press("Escape", 4)
        check(run.closed() and goes_on(run.game), f"look: the game goes on ({language})")
        run.game.stop()


def main():
    os.makedirs(run_game.output, exist_ok=True)
    display = subprocess.Popen(["Xvfb", run_game.DISPLAY, "-screen", "0",
                                f"{run_game.WIDTH}x{run_game.HEIGHT}x24", "-nolisten", "tcp"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.environ["DISPLAY"] = run_game.DISPLAY
    try:
        for _ in range(100):
            if os.path.exists("/tmp/.X11-unix/X" + run_game.DISPLAY[1:]):
                break
            time.sleep(0.1)
        time.sleep(0.5)
        for test in (test_settings, test_states, test_key_map, test_database, test_large_database, test_custom,
                     test_pictures):
            print(f"== {test.__name__}: {test.__doc__ or ''}", flush=True)
            try:
                test()
            except Exception as error:  # the next test still runs
                check(False, f"{test.__name__}: {type(error).__name__}: {error}")
    finally:
        display.terminate()
        display.wait()
    print(f"{len(run_game.failures)} checks FAILED" if run_game.failures else "all checks passed")
    for text in run_game.failures:
        print("   ", text)
    return bool(run_game.failures)


if __name__ == "__main__":
    sys.exit(main())
