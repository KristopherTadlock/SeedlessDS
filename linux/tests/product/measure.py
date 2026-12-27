#!/usr/bin/env python3
"""What the screens cost while nobody looks at them.

    measure.py BEFORE AFTER smoke.nds devices.so OUTPUT

BEFORE is the program of the last commit without screens. Both play the test
game on the virtual display in turns: the new one without its menu, and after
its menu was opened and closed ten times. Of each the script takes the time
between frames, the processor time of the thread that draws, that of the
whole program, and the memory that only this program uses.
"""
import os
import shutil
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
before, after, rom, devices, output = (os.path.abspath(path) for path in sys.argv[1:6])
sys.argv = [sys.argv[0], after, rom, devices, output]  # as run_game.py reads them
sys.path.insert(0, os.path.join(HERE, ".."))
import run_game as base  # noqa: E402
from run_game import check, folder, keys, settings  # noqa: E402

ROUNDS, SECONDS = 5, 12
CASES = ("before", "after", "ten")


def median(values):
    values = sorted(values)
    return values[len(values) // 2]


def play(case, number):
    name = f"measure-{case}-{number}"
    roms, home = folder(name + ".roms"), folder(name + ".home")
    path = os.path.join(roms, "game.nds")
    shutil.copy(rom, path)
    settings(home, "seedless_config", [("_DualScreenPreset", "int", 0)])
    settings(home, "ra_settings", [("enabled", "boolean", "false")])
    times = os.path.join(base.output, name + ".times")
    base.program = before if case == "before" else after
    game = base.Game(name, path, home=home, env={"LD_PRELOAD": devices, "SWAP_TIMES": times})
    if not game.runs():
        game.stop()
        return None
    time.sleep(3)
    if case == "ten":
        for count in range(1, 11):
            keys("Escape")
            check(game.wait_for(lambda: game.log().count("seedlessds: menu") == count, 3), f"{name}: open")
            time.sleep(0.3)
            keys(*["Left"] * 20, "Right", "Right", "Return", "Escape", "Escape")  # the settings too
            check(game.wait_for(lambda: game.log().count("seedlessds: game\n") == count, 3), f"{name}: closed")
            time.sleep(0.3)
        time.sleep(3)
    first, used, began = os.path.getsize(times) // 16, base.processor_time(game), time.monotonic()
    time.sleep(SECONDS)
    whole = (base.processor_time(game) - used) / (time.monotonic() - began)
    memory = base.memory(game)
    data = base.read(times)
    game.stop()
    frames = [struct.unpack_from("<2q", data, at * 16) for at in range(first, len(data) // 16)]
    gaps = sorted((b[0] - a[0]) / 1e6 for a, b in zip(frames, frames[1:]))
    return {
        "frame ms": sum(gaps) / len(gaps),
        "slow frame ms": gaps[len(gaps) * 99 // 100],
        "thread ms": (frames[-1][1] - frames[0][1]) / 1e6 / (len(frames) - 1),
        "program %": whole * 100,
        "memory kB": memory,
    }


def main():
    os.makedirs(base.output, exist_ok=True)
    display = subprocess.Popen(["Xvfb", base.DISPLAY, "-screen", "0", f"{base.WIDTH}x{base.HEIGHT}x24", "-nolisten", "tcp"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.environ["DISPLAY"] = base.DISPLAY
    results = {case: [] for case in CASES}
    try:
        time.sleep(1.5)
        for number in range(ROUNDS):
            for case in CASES if number % 2 == 0 else reversed(CASES):
                result = play(case, number)
                if result:
                    results[case].append(result)
    finally:
        display.terminate()
        display.wait()
    if check(all(len(results[case]) == ROUNDS for case in CASES), "measure: every run counts"):
        middle = {case: {name: median([r[name] for r in results[case]]) for name in results[case][0]} for case in CASES}
        lines = [f"{'the median of ' + str(ROUNDS):22}" + "".join(f"{case:>12}" for case in CASES)]
        lines += [f"{name:22}" + "".join(f"{middle[case][name]:12.3f}" for case in CASES) for name in middle["before"]]
        lines += ["", "every run:"]
        for case in CASES:
            lines += [f"{case:8}" + "  ".join(f"{name} {value:.3f}" for name, value in r.items()) for r in results[case]]
        print("\n".join(lines))
        with open(os.path.join(base.output, "measure.log"), "w", encoding="utf-8") as file:
            file.write("\n".join(lines) + "\n")
        old = middle["before"]
        for case in CASES[1:]:
            new = middle[case]
            check(new["frame ms"] < old["frame ms"] * 1.02, f"measure: {case}: as many frames")
            check(new["thread ms"] < old["thread ms"] * 1.1 + 0.05, f"measure: {case}: no more work for a frame")
            check(new["program %"] < old["program %"] * 1.1 + 1, f"measure: {case}: nor for the program")
        # In four runs of CI it took 1.1 to 1.5 MB more, while one program
        # alone was between 90.8 and 93.0 MB. The limit leaves room for that.
        check(middle["after"]["memory kB"] < old["memory kB"] + 2500, "measure: the menu's code takes little memory")
        # Closing it also gives back what the start of the game left unused.
        check(middle["ten"]["memory kB"] < old["memory kB"] + 1000, "measure: the menu leaves nothing behind")
    print(f"{len(base.failures)} checks FAILED" if base.failures else "all checks passed")
    for text in base.failures:
        print("   ", text)
    return bool(base.failures)


if __name__ == "__main__":
    sys.exit(main())
