#!/usr/bin/env python3
"""RetroAchievements in the installed program, from the start to the end.

    run_ra.py /usr/bin/seedlessds smoke.nds swap_block.so OUTPUT

Like run_game.py, whose helpers it uses. The server is fake_server.py on this
machine, which ra_host_override.xml names, and the pictures it gives have
colours that the test looks for on the display. Signing in with a password is
in session.cpp: here the token of an earlier time is there.
"""
import array
import math
import os
import shutil
import stat
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import run_game as base  # noqa: E402  it reads the arguments
from fake_server import PASSWORD, TOKEN, USER, Server, nds_hash  # noqa: E402
from run_game import HOTKEYS, check, folder, keys, picture, settings  # noqa: E402

BADGE, AVATAR, ICON = (40, 160, 255), (255, 90, 160), (90, 220, 90)
# The ROM's block is at 0x300000 of the main memory: a key at 0x20, frames at 8.
ACHIEVEMENTS = [(1, "Any Key", 5, "d0xX300020!=0xX300020"), (2, "Not Today", 10, "0xX300008=4294967295")]
ACHIEVEMENTS_ROW = 6  # of the menu
ABOVE = 119           # rows of the display over the game's picture
GONE_SECONDS = 9      # the pop-ups of the start, or that of an unlock


def shown(color, name, rows=base.HEIGHT):
    """How many points of the display have about this colour. The game has all
    colours; above it is a black part, where the pop-ups are."""
    data = picture(name)[:rows * base.WIDTH * 3]
    return sum(1 for i in range(0, len(data), 3)
               if abs(data[i] - color[0]) + abs(data[i + 1] - color[1]) + abs(data[i + 2] - color[2]) < 24)


def appears(color, name, seconds=6, least=300, rows=base.HEIGHT):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        count = shown(color, name, rows)
        if count >= least:
            return count
        time.sleep(0.1)
    return 0


def speed(game, seconds=2):
    frames, began = game.shared()["frames9"], time.monotonic()
    time.sleep(seconds)
    return (game.shared()["frames9"] - frames) / (time.monotonic() - began)


def press_up():
    """Long enough for a frame to see it."""
    subprocess.run(["xdotool", "keydown", "Up"], check=True)
    time.sleep(0.2)
    subprocess.run(["xdotool", "keyup", "Up"], check=True)


def tone(path, pitch):
    """How loud this pitch is in each twentieth of a second of the left channel."""
    samples = array.array("h", base.read(path)[: os.path.getsize(path) // 4 * 4])[::2]
    size, found = 2205, []
    factor = 2 * math.cos(2 * math.pi * pitch / 44100)
    for start in range(0, len(samples) - size, size):
        one = two = 0.0
        for sample in samples[start:start + size]:
            one, two = sample + factor * one - two, one
        found.append(2 * math.sqrt(max(one * one + two * two - factor * one * two, 0)) / size)
    return found


def start(name, server, enabled="true", env=None):
    roms, home = folder(name + ".roms"), folder(name + ".home")
    path = os.path.join(roms, "Smoke (RA).nds")
    shutil.copy(base.rom, path)
    settings(home, "keymap", HOTKEYS)
    settings(home, "ra_settings", [("enabled", "boolean", enabled)])
    settings(home, "ra_host_override", [("client_host", "string", server.host)])
    data = os.path.join(home, ".config/seedlessds")
    with open(os.path.join(data, "ra_token"), "w", encoding="utf-8") as file:
        file.write(f"{USER}\n{TOKEN}\n")
    os.chmod(file.name, 0o600)
    game = base.Game(name, path, home=home, env=env)
    if game.runs() and check(game.shared() is not None, f"{name}: the game's memory is found"):
        return game
    game.stop()
    return None


def stop(game, most):
    """Ends the game and looks for what must not be in its log."""
    began = time.monotonic()
    game.stop()
    took = time.monotonic() - began
    check(took < most, f"{game.name}: the end takes {took:.2f} s")
    log = game.log()
    check(TOKEN not in log and PASSWORD not in log and USER not in log, f"{game.name}: no name or token in the log")
    check(base.save_is_good(os.path.join(base.output, game.name + ".roms", "Smoke (RA).dsv")),
          f"{game.name}: the save is there")


def new_server(port=0):
    return Server(nds_hash(base.rom), ACHIEVEMENTS, port)


def test_play():
    """The token of the last time, the pop-ups, an unlock, the lists and a state."""
    server = new_server()
    sound = os.path.join(base.output, "ra.raw")  # SDL writes what is played into it
    game = start("ra", server, env={"SDL_AUDIODRIVER": "disk", "SDL_DISKAUDIOFILE": sound})
    if not game:
        return
    check(game.wait_for("the game is known: 2 achievements, 0 unlocked", 10), "ra: the server knows the game")
    logins = [item for item in server.requests if item[0] == "login2"]
    check(len(logins) == 1 and logins[0][1].get("t") == TOKEN and "p" not in logins[0][1], "ra: one login, with the token")
    agent = logins[0][2].get("User-Agent", "")
    check(agent.startswith("SeedlessDS/1.0.1 rcheevos/"), f"ra: it says who it is: {agent}")
    count = appears(AVATAR, "ra-1-welcome", rows=ABOVE)
    check(count, f"ra: the welcome with the avatar ({count} points)")
    count = appears(ICON, "ra-2-playing", rows=ABOVE)
    check(count, f"ra: the game's name with its icon ({count} points)")
    rate = speed(game)
    check(50 < rate < 70, f"ra: the game runs under it ({rate:.1f} frames a second)")
    time.sleep(GONE_SECONDS)
    check(max(picture("ra-3-gone")[:ABOVE * base.WIDTH * 3]) == 0, "ra: it goes again")

    check(server.count("awardachievement") == 0, "ra: nothing is unlocked by itself")
    subprocess.run(["xdotool", "keydown", "Up"], check=True)
    check(server.wait_for("awardachievement", 1, 5), "ra: a key unlocks one")
    count = appears(BADGE, "ra-4-unlock", 4, rows=ABOVE)
    check(count, f"ra: with its picture ({count} points)")
    rate = speed(game)
    subprocess.run(["xdotool", "keyup", "Up"], check=True)
    check(50 < rate < 70, f"ra: the game is not paused for it ({rate:.1f} frames a second)")
    award = [item for item in server.requests if item[0] == "awardachievement"][0][1]
    check(award["a"] == "1" and award["h"] == "0" and award["m"] == server.hash, f"ra: what was sent: a={award['a']} h={award['h']}")
    time.sleep(GONE_SECONDS - 3)
    check(max(picture("ra-5-gone")[:ABOVE * base.WIDTH * 3]) == 0, "ra: it goes again")

    keys("Escape")
    game.wait_for("seedlessds: menu", 3)
    keys(*["Right"] * ACHIEVEMENTS_ROW)
    time.sleep(0.3)
    picture("ra-6-menu")
    keys("Return")
    count = appears(BADGE, "ra-7-achievements", 5)
    check(count, f"ra: the list of achievements ({count} points)")
    keys("Return")
    time.sleep(0.5)
    picture("ra-8-details")
    keys("Escape", "Escape", "Right", "Return")
    time.sleep(0.5)
    picture("ra-9-leaderboards")
    keys("Return")
    check(server.wait_for("lbinfo", 1, 5), "ra: the entries of a leaderboard")
    count = appears(AVATAR, "ra-10-entries", 5, 100)
    check(count, f"ra: with the avatars ({count} points)")
    keys("Escape", "Escape", "Escape")
    check(game.wait_for("seedlessds: game\n", 3) and speed(game, 1) > 50, "ra: the game goes on")

    progress = os.path.join(base.output, "ra.roms/Smoke (RA)_8.ra")  # beside the state
    keys("F2")
    check(game.wait_for(lambda: base.state_size(progress) > 0, 10), "ra: a state keeps the achievements' progress")
    time.sleep(2)
    before = game.shared()["frames9"]
    keys("F4")
    check(game.wait_for(lambda: game.shared()["frames9"] < before, 5), "ra: and is loaded")
    check(speed(game) > 50, "ra: the game goes on after it")
    check(server.count("awardachievement") == 1, "ra: which unlocks nothing")
    token = os.path.join(game.data, "ra_token")
    check(stat.S_IMODE(os.stat(token).st_mode) == 0o600, "ra: the token is for its owner only")
    stop(game, 1.5)
    server.stop()
    loud = [strength > 5000 for strength in tone(sound, 987.77)]
    check(1 <= sum(loud) <= 8 and "no sound" not in game.log(),
          f"ra: the sound of the unlock, once ({sum(loud)} of {len(loud)} parts)")


def test_exit():
    """The end while the server says nothing."""
    for kind in ("login2", "achievementsets", "awardachievement"):
        server = new_server()
        server.mode = {kind: "hang"}
        game = start("ra-exit-" + kind, server)
        if not game:
            return
        if kind == "awardachievement":
            game.wait_for("the game is known", 10)
            time.sleep(0.5)
            press_up()
        check(server.wait_for(kind, 1, 10), f"ra-exit: {kind} is under way")
        rate = speed(game)
        check(50 < rate < 70, f"ra-exit: the game does not wait for it ({rate:.1f} frames a second)")
        time.sleep(1)
        stop(game, 2)
        server.stop()


def test_server_gone():
    """No server at the start, then one, then none during an unlock."""
    server = new_server()
    port = server.port
    server.stop()
    game = start("ra-gone", server)
    if not game:
        return
    check(game.wait_for("signing in did not work", 15), "ra-gone: nobody answers")
    rate = speed(game)
    check(50 < rate < 70, f"ra-gone: the game runs ({rate:.1f} frames a second)")
    server = new_server(port)
    check(game.wait_for("the game is known", 40), "ra-gone: it is found when it is there")
    time.sleep(1)
    server.stop()
    press_up()
    check(game.wait_for("unlocked: Any Key", 5), "ra-gone: an unlock without it")
    time.sleep(3)
    server = new_server(port)
    check(server.wait_for("awardachievement", 1, 40), "ra-gone: is sent when it is back")
    stop(game, 1.5)
    server.stop()


def test_off():
    """Switched off, nobody is asked for anything."""
    server = new_server()
    game = start("ra-off", server, "false")
    if not game:
        return
    press_up()
    time.sleep(3)
    check(not server.requests, f"ra-off: no request: {server.requests}")
    check("achievements" not in game.log(), "ra-off: and no word of it")
    stop(game, 1)
    server.stop()


def main():
    display = subprocess.Popen(["Xvfb", base.DISPLAY, "-screen", "0", f"{base.WIDTH}x{base.HEIGHT}x24", "-nolisten",
                                "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.environ["DISPLAY"] = base.DISPLAY
    try:
        for _ in range(100):
            if os.path.exists("/tmp/.X11-unix/X" + base.DISPLAY[1:]):
                break
            time.sleep(0.1)
        time.sleep(0.5)
        for test in (test_play, test_exit, test_server_gone, test_off):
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
