#!/usr/bin/env python3
"""Runs the installed program with the core's test ROM on a virtual display.

    run_game.py /usr/bin/seedlessds smoke.nds swap_block.so OUTPUT

It needs Xvfb, xdotool and ImageMagick, and Mesa for OpenGL ES. The keys are
real key events of the display, and what the game does is read from its memory,
so the program has nothing in it for the tests.
"""
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import time
import zipfile

WIDTH, HEIGHT = 640, 480
DISPLAY = ":77"
STOP_SECONDS = 5
MAGIC = struct.pack("<2I", 0x54455354, 0x54455354)
BACKUP = bytes(0xA5 ^ (i * 17 & 0xFF) for i in range(16))  # rom/shared.h
BACKUP_ADDRESS = 0x100
SAVED_ADDRESS = 0x200  # Select saves a frame number here
STATE_BYTES = 10000

program, rom, swap_block, output = (os.path.abspath(p) for p in sys.argv[1:5])
failures = []


def check(condition, text):
    print(("ok      " if condition else "FAILED  ") + text, flush=True)
    if not condition:
        failures.append(text)
    return condition


def read(path):
    try:
        with open(path, "rb") as file:
            return file.read()
    except OSError:
        return None


def state_size(path):
    """A state is compressed; the test ROM's is small."""
    return os.path.getsize(path) if os.path.exists(path) else 0


def save_is_good(path):
    data = read(path)
    return data is not None and data[BACKUP_ADDRESS:BACKUP_ADDRESS + 16] == BACKUP


def saved_number(path):
    data = read(path)
    return struct.unpack_from("<I", data, SAVED_ADDRESS)[0] if data and len(data) > SAVED_ADDRESS + 4 else None


def mark(path):
    """Gives a save progress where the ROM does not write."""
    data = bytearray(read(path))
    data[0x40:0x48] = b"PROGRESS"
    with open(path, "wb") as file:
        file.write(data)
    return bytes(data)


def keys(*names):
    subprocess.run(["xdotool", "key", *names], check=True)


def picture(name):
    """The display as rows of (r, g, b) bytes."""
    path = os.path.join(output, name + ".png")
    subprocess.run(["import", "-window", "root", path], check=True)
    data = subprocess.run(["convert", path, "-depth", "8", "rgb:-"], check=True, capture_output=True).stdout
    assert len(data) == WIDTH * HEIGHT * 3, len(data)
    return data


def lit(data, x, y, width, height):
    """How much of a rectangle is not black, and how many colours it has."""
    pixels = [data[(row * WIDTH + column) * 3:(row * WIDTH + column) * 3 + 3]
              for row in range(y, y + height, 3) for column in range(x, x + width, 3)]
    return sum(max(p) > 8 for p in pixels) / len(pixels), len(set(pixels))


class Game:
    def __init__(self, name, path, env=None, home=None):
        self.name = name
        self.home = home or os.path.join(output, name + ".home")
        self.data = os.path.join(self.home, ".config/seedlessds")
        os.makedirs(self.home, exist_ok=True)
        self.log_path = os.path.join(output, name + ".log")
        self.log_file = open(self.log_path, "wb")
        environment = {**os.environ, "HOME": self.home, "DISPLAY": DISPLAY, "SDL_VIDEODRIVER": "x11",
                       "SDL_VIDEO_X11_FORCE_EGL": "1", "SDL_AUDIODRIVER": "dummy", "SDL_TOUCH_MOUSE_EVENTS": "0",
                       "LIBGL_ALWAYS_SOFTWARE": "1", **(env or {})}
        self.process = subprocess.Popen([program, path], env=environment, stdin=subprocess.DEVNULL,
                                        stdout=self.log_file, stderr=subprocess.STDOUT)
        self.block = None
        self.wanted_error = None    # what a test brings about

    def log(self):
        return read(self.log_path).decode("utf-8", "replace")

    def wait_for(self, what, seconds=60):
        """Waits for a text in the log or for a function to be true."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if (what in self.log()) if isinstance(what, str) else what():
                return True
            if self.process.poll() is not None:
                break
            time.sleep(0.02)
        return (what in self.log()) if isinstance(what, str) else bool(what())

    def runs(self, seconds=60):
        good = self.wait_for("the game runs", seconds)
        check(good, f"{self.name}: the game runs")
        if not good:
            print(self.log())
        return good

    def shared(self):
        """The ROM's results, from the program's memory."""
        with open(f"/proc/{self.process.pid}/maps", encoding="ascii") as maps, \
                open(f"/proc/{self.process.pid}/mem", "rb", buffering=0) as memory:
            if self.block is None:
                for line in maps:
                    match = re.match(r"([0-9a-f]+)-([0-9a-f]+) rw", line)
                    start, end = (int(v, 16) for v in match.groups()) if match else (0, 0)
                    if not 0x100000 <= end - start <= 0x20000000:
                        continue
                    try:
                        memory.seek(start)
                        found = memory.read(end - start).find(MAGIC)
                    except OSError:
                        continue
                    if found >= 0:
                        self.block = start + found
                        break
                else:
                    return None
            memory.seek(self.block)
            names = ("magic9", "magic7", "frames9", "frames7", "passed9", "failed9", "passed7", "failed7", "keys")
            values = struct.unpack("<39I", memory.read(39 * 4))
            return {**dict(zip(names, values)), "saved": values[38]}

    def save_in_game(self, path):
        """Presses Select, which is Q here. The core writes the file a second
        later, so it must not be there yet."""
        if not check(self.shared() is not None, f"{self.name}: the game's memory is found"):
            return 0
        # The number is that of the frame: not the one a game before this saved.
        old = saved_number(path) or 0
        if old != 0xffffffff:  # a place that no game has written
            self.wait_for(lambda: self.shared()["frames9"] > old + 5, 30)
        subprocess.run(["xdotool", "keydown", "q"], check=True)
        good = self.wait_for(lambda: self.shared()["saved"] != 0, 3)
        early = saved_number(path)
        saved = self.shared()["saved"]
        subprocess.run(["xdotool", "keyup", "q"], check=True)
        check(good and early != saved, f"{self.name}: the game saves ({saved}, {early} in the file)")
        return saved

    def stop(self, number=signal.SIGTERM):
        began = time.monotonic()
        self.process.send_signal(number)
        try:
            code = self.process.wait(STOP_SECONDS)
        except subprocess.TimeoutExpired:
            code = "none"
            self.process.kill()
            self.process.wait()
        took = time.monotonic() - began
        self.log_file.close()
        if not check(code == 0, f"{self.name}: signal {number} ends it with 0 ({code}) in {took:.2f} s"):
            print(self.log())
        errors = [line for line in self.log().splitlines() if "error" in line.lower()]
        if not self.wanted_error:
            check(not errors, f"{self.name}: no error in the log")
        else:
            check(errors and all(self.wanted_error in line for line in errors),
                  f"{self.name}: \"{self.wanted_error}\" is the only error in the log")
        return code == 0


def folder(name):
    path = os.path.join(output, name)
    shutil.rmtree(path, ignore_errors=True)
    os.makedirs(path)
    return path


def settings(home, name, values):
    path = os.path.join(home, ".config/seedlessds/shared_prefs")
    os.makedirs(path, exist_ok=True)
    lines = [f'    <{kind} name="{key}" value="{value}" />' if kind != "string"
             else f'    <string name="{key}">{value}</string>' for key, kind, value in values]
    with open(os.path.join(path, name + ".xml"), "w", encoding="utf-8") as file:
        file.write("<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
                   + "\n".join(lines) + "\n</map>\n")


HOTKEYS = [("s_1", "int", 136), ("s_2", "int", 132), ("s_3", "int", 134), ("s_4", "int", 137),
           ("_KeyMapVer", "int", 2), ("k_11", "int", 45)]


def test_play():
    """Picture, keys, states and the save, as Thimsy starts it."""
    roms = folder("play.roms")
    game_path = os.path.join(roms, "Smoke (Test).nds")
    shutil.copy(rom, game_path)
    home = folder("play.home")
    settings(home, "keymap", HOTKEYS)
    game = Game("play", game_path, home=home)
    if not game.runs():
        game.stop()
        return
    time.sleep(2)

    first, second = picture("play-1"), None
    for side, x in (("top", 0), ("bottom", 320)):
        share, colours = lit(first, x, 120, 320, 240)
        check(share > 0.5 and colours > 8, f"play: the {side} screen has a picture ({share:.0%} lit, {colours} colours)")
    share, _ = lit(first, 0, 0, 640, 119)
    check(share == 0, "play: black above the screens")
    time.sleep(0.5)
    second = picture("play-2")
    check(first != second, "play: the picture moves")

    shared = game.shared()
    if check(shared is not None, "play: the game's memory is found"):
        print("        ", shared)
        check(shared["failed9"] == 0 and shared["failed7"] == 0, "play: the ROM's own checks pass")
        keys_before = shared["keys"]
        subprocess.run(["xdotool", "keydown", "Up"], check=True)
        check(game.wait_for(lambda: game.shared()["keys"] != keys_before, 3), "play: a key reaches the game")
        subprocess.run(["xdotool", "keyup", "Up"], check=True)
        check(game.wait_for(lambda: game.shared()["keys"] == keys_before, 3), "play: and is let go")

        frames = game.shared()["frames9"]
        began = time.monotonic()
        time.sleep(3)
        speed = (game.shared()["frames9"] - frames) / (time.monotonic() - began)
        check(50 < speed < 70, f"play: {speed:.1f} frames a second")

        # A state that is not there must not end the game.
        keys("F4")
        time.sleep(1)
        now = game.shared()["frames9"]
        check(game.process.poll() is None and now > frames, "play: loading no state does nothing")

        state = os.path.join(roms, "Smoke (Test)_8.dss")
        keys("F2")
        saved_at = game.shared()["frames9"]
        good = game.wait_for(lambda: state_size(state) > STATE_BYTES, 10)
        check(good, f"play: F2 makes a state next to the game ({state_size(state)} bytes)")
        time.sleep(3)
        later = game.shared()["frames9"]
        keys("F4")
        check(game.wait_for(lambda: game.shared()["frames9"] < later - 60, 5),
              f"play: F4 loads it (saved at {saved_at}, {later} before, {game.shared()['frames9']} after)")
        time.sleep(1)
        after = game.shared()["frames9"]
        time.sleep(1)
        check(game.shared()["frames9"] > after, "play: the game goes on after it")
        picture("play-3")

        keys("F6")
        time.sleep(0.3)
        frames, began = game.shared()["frames9"], time.monotonic()
        time.sleep(2)
        fast = (game.shared()["frames9"] - frames) / (time.monotonic() - began)
        keys("F6")
        check(fast > speed * 1.2, f"play: F6 makes it fast ({fast:.1f} frames a second)")

        keys("F7")
        time.sleep(0.5)
        check(game.process.poll() is None, "play: F7 swaps the screens")
        picture("play-4")

        # a state asked for just before the end still gets written
        os.remove(state)
        keys("F2")
    game.stop()
    check(state_size(state) > STATE_BYTES, f"play: the last state is there ({state_size(state)} bytes)")
    save = os.path.join(roms, "Smoke (Test).dsv")
    check(save_is_good(save), "play: the save is next to the game")
    check(sorted(os.listdir(roms)) == ["Smoke (Test).dsv", "Smoke (Test).nds", "Smoke (Test)_8.dss"],
          f"play: nothing else is there: {sorted(os.listdir(roms))}")
    for name in ("game_database.xml", "config/LC_default.dat", "system/nds_bios_arm7_replacement.bin",
                 "system/nds_bios_arm9_replacement.bin", "shaders/sharp_bilinear.dfx", "shaders/smaa/AreaTexRGB.raw"):
        path = os.path.join(game.data, name)
        check(read(path) == read(os.path.join("/usr/share/seedlessds", name)), f"play: {name} is installed")


def test_stops():
    """SIGTERM at any time, with a save that has to live through it."""
    roms = os.path.join(output, "play.roms")
    game_path = os.path.join(roms, "Smoke (Test).nds")
    save = os.path.join(roms, "Smoke (Test).dsv")
    marked = mark(save)
    for number, delay in enumerate((0, 0.02, 0.05, 0.1, 0.2, 0.4, 0.8, 1.5)):
        game = Game(f"stop-{number}", game_path, home=os.path.join(output, "play.home"))
        game.wait_for(" with ")  # the window is there
        time.sleep(delay)
        game.stop()
        check(read(save) == marked, f"stop-{number}: the save is whole after {delay} s")
    for number in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        game = Game(f"signal-{number}", game_path, home=os.path.join(output, "play.home"))
        saved = game.save_in_game(save) if game.runs() else 0
        game.stop(number)
        check(saved and saved_number(save) == saved, f"signal-{number}: a save just before the end is in the file")
        check(read(save)[0x40:0x48] == b"PROGRESS", f"signal-{number}: with what was there")


def test_blocked():
    """The display takes no frames while Thimsy's Quick Menu is open."""
    roms = folder("blocked.roms")
    game_path = os.path.join(roms, "game.nds")
    shutil.copy(rom, game_path)
    block = os.path.join(output, "block")
    save = os.path.join(roms, "game.dsv")
    home = folder("blocked.home")
    settings(home, "keymap", HOTKEYS)
    game = Game("blocked", game_path, env={"LD_PRELOAD": swap_block, "SWAP_BLOCK": block}, home=home)
    if not game.runs():
        game.stop()
        return
    time.sleep(1)
    game.shared()
    open(block, "w").close()
    check(game.wait_for("paused", 3), "blocked: the game pauses")
    time.sleep(0.5)
    frames = game.shared()["frames9"]
    time.sleep(1)
    check(game.shared()["frames9"] == frames, "blocked: and stands still")
    os.remove(block)
    check(game.wait_for("goes on", 3), "blocked: it goes on")
    time.sleep(1)
    check(game.shared()["frames9"] > frames + 30, "blocked: and runs")
    saved = game.save_in_game(save)
    open(block, "w").close()
    time.sleep(1)
    check(saved_number(save) != saved, "blocked: the save waits with the game")
    game.stop()
    os.remove(block)
    check(save_is_good(save) and saved_number(save) == saved, "blocked: the save is there")


def test_settings():
    """The layout and filter Thimsy sets at 640x480, a zip, another folder, no sound."""
    roms, saves = folder("set.roms"), folder("set.saves")
    game_path = os.path.join(roms, "packed.zip")
    with zipfile.ZipFile(game_path, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.write(rom, "inside.nds")
    home = folder("set.home")
    settings(home, "seedless_config", [
        ("_CurrentFx", "string", "sharp_bilinear"), ("_DualScreenPreset", "int", 0), ("_SaveLocation", "int", 2),
        ("_SaveFolder", "string", saves), ("_RawSavFormat", "boolean", "true"), ("_InternalRes", "int", 0)])
    settings(home, "ctrl_layout", [
        ("top_scale", "float", 1.5), ("top_offx", "float", 0.375), ("top_offy", "float", -0.125),
        ("bot_scale", "float", 0.5), ("bot_offx", "float", -0.125), ("bot_offy", "float", 0.375)])
    game = Game("set", game_path, home=home, env={"SDL_AUDIODRIVER": "none-such"})
    if game.runs():
        time.sleep(2)
        data = picture("set")
        for name, area, want in (("top", (80, 0, 480, 360), True), ("bottom", (240, 360, 160, 120), True),
                                 ("left", (0, 0, 78, 480), False), ("right", (562, 0, 78, 480), False),
                                 ("below", (81, 362, 157, 118), False)):
            share, colours = lit(data, *area)
            check(share > 0.5 and colours > 8 if want else share == 0,
                  f"set: {name} is {'a picture' if want else 'black'} ({share:.0%} lit, {colours} colours)")
        check("cannot use the filter" not in game.log(), "set: the filter is there")
        check("no sound" in game.log(), "set: it runs without sound")
    game.stop()
    check(save_is_good(os.path.join(saves, "packed.sav")), "set: the save is in the chosen folder")
    check(os.listdir(roms) == ["packed.zip"], "set: and not next to the game")


def test_read_only():
    """A card that cannot be written to, with a save on it, and that can again."""
    roms, home = folder("fixed.roms"), folder("fixed.home")
    game_path, save = os.path.join(roms, "game.nds"), os.path.join(roms, "game.dsv")
    copy = os.path.join(home, ".config/seedlessds/user/backup/game.dsv")
    settings(home, "keymap", HOTKEYS)
    shutil.copy(rom, game_path)
    shutil.copy(os.path.join(output, "play.roms/Smoke (Test).dsv"), save)
    marked = mark(save)
    os.chmod(roms, 0o555)
    saved = 0
    for name in ("fixed-1", "fixed-2"):
        game = Game(name, game_path, home=home)
        saved = game.save_in_game(copy) if game.runs() else 0
        game.stop()
        check(saved and saved_number(copy) == saved and read(copy)[0x40:0x48] == b"PROGRESS",
              f"{name}: the game goes on from the card's save in the app's folder")
        check(read(save) == marked, f"{name}: the card's save is as it was")
    os.chmod(roms, 0o755)
    game = Game("fixed-3", game_path, home=home)
    if game.runs():
        time.sleep(1.5)
    game.stop()
    check(saved_number(save) == saved and read(save)[0x40:0x48] == b"PROGRESS",
          "fixed-3: what was played is on the card again")
    check(not os.path.exists(copy), "fixed-3: and not in the app's folder")


def share_same(first, second):
    same = sum(first[i:i + 3] == second[i:i + 3] for i in range(0, len(first), 3))
    return same / (len(first) / 3)


def stands_still(game, seconds=1.0):
    frames = game.shared()["frames9"]
    time.sleep(seconds)
    return game.shared()["frames9"] == frames


def goes_on(game, seconds=5):
    frames = game.shared()["frames9"]
    return game.wait_for(lambda: game.shared()["frames9"] > frames + 20, seconds)


def memory(game):
    """What only this program uses, in kB: not the font files in the cache."""
    with open(f"/proc/{game.process.pid}/smaps_rollup", encoding="ascii") as file:
        fields = {line.split(":")[0]: line.split()[1] for line in file if ":" in line and line.rstrip().endswith("kB")}
    return int(fields["Private_Dirty"])


def mapped(game, name):
    with open(f"/proc/{game.process.pid}/maps", encoding="utf-8", errors="replace") as maps:
        return name in maps.read()


def processor_time(game):
    """in seconds"""
    with open(f"/proc/{game.process.pid}/stat", encoding="utf-8", errors="replace") as file:
        fields = file.read().rsplit(")", 1)[1].split()
    return (int(fields[11]) + int(fields[12])) / os.sysconf("SC_CLK_TCK")


def test_menu():
    """The menu over the game: it stands still, goes on, and the menu's memory is freed."""
    roms = folder("menu.roms")
    game_path = os.path.join(roms, "Smoke (Menu).nds")
    shutil.copy(rom, game_path)
    home = folder("menu.home")
    settings(home, "keymap", HOTKEYS)
    game = Game("menu", game_path, home=home)
    if not game.runs() or not check(game.shared() is not None, "menu: the game's memory is found"):
        game.stop()
        return
    time.sleep(1.5)
    check(not mapped(game, "manrope"), "menu: nothing of it is there while the game runs")

    def opened(number):
        return game.wait_for(lambda: game.log().count("seedlessds: menu") == number, 3)

    def closed(number):
        return game.wait_for(lambda: game.log().count("seedlessds: game\n") == number, 3)

    # A held key does not stay held in the game.
    keys_before = game.shared()["keys"]
    subprocess.run(["xdotool", "keydown", "Up"], check=True)
    game.wait_for(lambda: game.shared()["keys"] != keys_before, 3)
    before = picture("menu-0-game")
    keys("Escape")
    check(opened(1), "menu: Escape opens it")
    subprocess.run(["xdotool", "keyup", "Up"], check=True)
    time.sleep(0.5)
    check(stands_still(game), "menu: the game stands still")
    menu = picture("menu-1-open")
    same = share_same(before, menu)
    check(same < 0.5, f"menu: the picture is another one ({same:.0%} the same)")
    check(mapped(game, "manrope-500.ttf") and mapped(game, "space_grotesk-600.ttf"), "menu: it has the app's fonts")
    check(picture("menu-1-again") == menu, "menu: nothing moves")
    used, began = processor_time(game), time.monotonic()
    time.sleep(2)
    share = (processor_time(game) - used) / (time.monotonic() - began)
    check(share < 0.1, f"menu: it takes no processor time while nothing happens ({share:.1%})")
    keys("Right", "Right")
    time.sleep(0.3)
    moved = picture("menu-2-moved")
    same = share_same(menu, moved)
    check(0.7 < same < 1, f"menu: the cursor moves ({same:.1%} the same)")
    keys("Return")  # Settings
    time.sleep(0.3)
    check(share_same(moved, picture("menu-3-settings")) < 0.98, "menu: another screen opens")
    keys("Escape")
    time.sleep(0.3)
    check(picture("menu-2-back") == moved, "menu: and closes")
    keys("F2")
    time.sleep(0.3)
    check(not [name for name in os.listdir(roms) if name.endswith(".dss")], "menu: the game's keys do nothing there")
    keys("Escape")
    check(closed(1), "menu: Escape closes it")
    check(goes_on(game), "menu: the game goes on")
    check(game.shared()["keys"] == keys_before, "menu: with no key held")
    time.sleep(0.5)
    check(not mapped(game, "manrope"), "menu: its fonts are gone")
    same = share_same(before, picture("menu-4-closed"))
    check(same > 0.5, f"menu: the game's picture is back ({same:.0%} the same)")

    # Memory: the first time makes what stays, so the later ones are compared.
    keys("Escape")
    opened(2)
    time.sleep(0.5)
    with_menu = memory(game)
    keys("Escape")
    closed(2)
    time.sleep(1)
    first = memory(game)
    for number in range(3, 23):
        keys("Escape")
        opened(number)
        time.sleep(0.1)
        keys("Down", "Down", "Escape")
        closed(number)
        time.sleep(0.05)
    time.sleep(1)
    last = memory(game)
    print(f"         {with_menu} kB with the menu, {first} kB after it, {last} kB after 20 more")
    check(with_menu - first > 500, f"menu: closing it frees memory ({with_menu - first} kB)")
    check(last - first < 1000, f"menu: opening it again and again keeps none ({last - first} kB)")
    check(goes_on(game), "menu: the game still goes on")

    # Close Lid, the fourth last row, and open it again
    count = 22

    def choose(steps_back, *then):
        nonlocal count
        count += 1
        keys("Escape")
        opened(count)
        keys(*["Right"] * 20)
        if steps_back:
            keys(*["Left"] * steps_back)
        if then:
            keys(*then)
        time.sleep(0.4)

    choose(3, "Return")
    check(closed(count) and "error" not in game.log(), "menu: Close Lid closes the menu")
    time.sleep(1)
    choose(3)
    picture("menu-5-lid")
    keys("Return")
    check(closed(count) and goes_on(game), "menu: and the game wakes up again")

    # Reset asks first
    late = game.shared()["frames9"]
    choose(1, "Return")
    picture("menu-6-reset")
    keys("Return")  # Cancel
    time.sleep(0.3)
    check("seedlessds: reset" not in game.log(), "menu: Reset does nothing when it is cancelled")
    keys("Return")
    time.sleep(0.2)
    keys("Right", "Return")
    check(closed(count) and "seedlessds: reset" in game.log(), "menu: Reset resets")
    check(game.wait_for(lambda: game.shared()["frames9"] < late, 10), "menu: the game starts again")
    check(goes_on(game), "menu: and runs")

    # SIGTERM with the menu open
    keys("Escape")
    opened(count + 1)
    game.stop()
    check(save_is_good(os.path.join(roms, "Smoke (Menu).dsv")), "menu: the save is there")


def test_menu_exit():
    """Escape bound to something else, and Exit in Chinese."""
    roms = os.path.join(output, "menu.roms")
    game_path = os.path.join(roms, "Smoke (Menu).nds")
    home = folder("exit.home")
    settings(home, "keymap", [("s_4", "int", 111), ("s_2", "int", 132), ("_KeyMapVer", "int", 2)])
    game = Game("exit", game_path, home=home, env={"LANG": "zh_CN.UTF-8", "LC_ALL": "", "LC_MESSAGES": ""})
    if not game.runs() or not check(game.shared() is not None, "exit: the game's memory is found"):
        game.stop()
        return
    time.sleep(1)
    keys("Escape")
    time.sleep(0.5)
    check("seedlessds: menu" not in game.log() and goes_on(game), "exit: a bound Escape does not open the menu")
    config = read(os.path.join(game.data, "shared_prefs/seedless_config.xml")) or b""
    check(b'<boolean name="_ScreenSwap" value="true" />' in config, "exit: it swaps the screens, and that is saved")
    game.stop()

    settings(home, "keymap", HOTKEYS)
    game = Game("exit-2", game_path, home=home, env={"LANG": "zh_CN.UTF-8", "LC_ALL": "", "LC_MESSAGES": ""})
    if not game.runs():
        game.stop()
        return
    time.sleep(1)
    keys("Escape")
    game.wait_for("seedlessds: menu", 3)
    time.sleep(0.5)
    picture("exit-1-menu")
    check(mapped(game, "NotoSansCJK"), "exit: the Chinese font is used")
    keys(*["Right"] * 20)
    keys("Return")
    time.sleep(0.4)
    picture("exit-2-question")
    check(game.process.poll() is None, "exit: it asks first")
    keys("Right", "Return")
    try:
        code = game.process.wait(STOP_SECONDS)
    except subprocess.TimeoutExpired:
        code = "none"
        game.process.kill()
    check(code == 0, f"exit: the program ends with 0 ({code})")
    check("error" not in game.log().lower(), "exit: no error in the log")


def test_bad_files():
    roms = folder("bad.roms")
    for name, data in (("empty.nds", b""), ("text.nds", b"this is not a game\n" * 100), ("broken.zip", b"PK\3\4x")):
        path = os.path.join(roms, name)
        with open(path, "wb") as file:
            file.write(data)
        game = Game("bad-" + name, path)
        try:
            code = game.process.wait(20)
        except subprocess.TimeoutExpired:
            code = "none"
            game.process.kill()
        if not check(code == 1 and "cannot load" in game.log(), f"{name}: a message and 1 ({code})"):
            print(game.log())
            if shutil.which("gdb"):
                subprocess.run(["gdb", "-batch", "-ex", "handle SIGUSR1 SIGPIPE nostop noprint", "-ex", "run",
                                "-ex", "bt 20", "-ex", "info registers", "--args", program, path], check=False,
                               timeout=60, env={**os.environ, "HOME": game.home, "SDL_AUDIODRIVER": "dummy",
                                                "SDL_VIDEO_X11_FORCE_EGL": "1"})
    for arguments, want in (([], 2), ([os.path.join(roms, "missing.nds")], 1)):
        done = subprocess.run([program, *arguments], stderr=subprocess.PIPE, check=False)
        check(done.returncode == want and done.stderr, f"{arguments}: {done.returncode}")


def main():
    os.makedirs(output, exist_ok=True)
    display = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{WIDTH}x{HEIGHT}x24", "-nolisten", "tcp"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.environ["DISPLAY"] = DISPLAY
    try:
        for _ in range(100):
            if os.path.exists("/tmp/.X11-unix/X" + DISPLAY[1:]):
                break
            time.sleep(0.1)
        time.sleep(0.5)
        for test in (test_play, test_stops, test_blocked, test_settings, test_read_only, test_menu, test_menu_exit,
                     test_bad_files):
            print(f"== {test.__name__}: {test.__doc__ or ''}", flush=True)
            try:
                test()
            except Exception as error:  # the next test still runs
                check(False, f"{test.__name__}: {type(error).__name__}: {error}")
    finally:
        display.terminate()
        display.wait()
    print(f"{len(failures)} checks FAILED" if failures else "all checks passed")
    for text in failures:
        print("   ", text)
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
