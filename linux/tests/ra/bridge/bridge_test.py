#!/usr/bin/env python3
"""Compares the app's ra_client.c before and after ra_core.c came out of it.

    bridge_test.py OLD_CPP NEW_CPP RCHEEVOS WORK

Both are built for this computer and loaded into Java, where RaNative.java goes
through a session with the answers of fake_server.py. What they give to the app
has to be the same to the last byte.
"""
import difflib
import glob
import json
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from fake_server import PASSWORD, TOKEN, USER, Server  # noqa: E402

old, new, rcheevos, work = (os.path.abspath(p) for p in sys.argv[1:5])
JAVA = os.environ["JAVA_HOME"]
os.makedirs(work, exist_ok=True)

achievements = [(1, "First Key", 5, "0xH0010=1"), (2, "Careful Step \u7a7f\u8fc7", 10, "0xH0011=1_T:0xH0012=1"),
                (3, "Ten Frames", 25, "M:0xH0014=1.10.")]
server = Server("", achievements)
server.host = "http://127.0.0.1:1"  # nothing goes over the network
user = {"u": USER, "t": TOKEN, "m": ""}
answers = os.path.join(work, "answers")
os.makedirs(answers, exist_ok=True)
for kind, values in (("login2", {"u": USER, "p": PASSWORD}), ("achievementsets", user), ("startsession", user),
                     ("ping", user), ("awardachievement", {**user, "a": "1"}), ("lbinfo", user),
                     ("refused", {})):
    data = server.api("login2" if kind == "refused" else kind, values)[1]
    if "AchievementsRemaining" in data:
        data["AchievementsRemaining"] = 0  # the event for all of them, too
    data.pop("ServerNow", None)
    if kind == "startsession":
        data["ServerNow"] = 1766000000
    with open(os.path.join(answers, kind + ".json"), "w", encoding="utf-8") as file:
        json.dump(data, file)
server.stop()

game = os.path.join(work, "game.nds")
rom = bytearray(0x1000)
struct.pack_into("<8I", rom, 0x20, 0x200, 0, 0, 0x100, 0x300, 0, 0, 0x100)
struct.pack_into("<I", rom, 0x68, 0x400)
with open(game, "wb") as file:
    file.write(rom)

subprocess.run([JAVA + "/bin/javac", "-d", work, os.path.join(HERE, "RaNative.java")], check=True)
sources = [path for folder in ("rcheevos", "rapi", "rhash") for path in glob.glob(f"{rcheevos}/src/{folder}/*.c")]
sources += [f"{rcheevos}/src/{name}.c" for name in ("rc_client", "rc_util", "rc_compat", "rc_version")]
outputs = []
for name, folder in (("old", old), ("new", new)):
    library = os.path.join(work, f"lib{name}.so")
    bridge = [path for path in (f"{folder}/ra_client.c", f"{folder}/ra_core.c") if os.path.exists(path)]
    assert len(bridge) == (1 if name == "old" else 2), bridge
    subprocess.run(["gcc", "-shared", "-fPIC", "-O1", "-g", "-std=gnu17", "-Wall", "-DRC_DISABLE_LUA=1",
                    "-DRC_CLIENT_SUPPORTS_HASH=1", "-I" + HERE, f"-I{rcheevos}/include", f"-I{rcheevos}/src",
                    f"-I{JAVA}/include", f"-I{JAVA}/include/linux", os.path.join(HERE, "app.c"), *bridge, *sources,
                    "-lz", "-lm", "-o", library], check=True)
    done = subprocess.run([JAVA + "/bin/java", "-Xcheck:jni", "-cp", work, "com.seedlessds.app.ra.RaNative", library,
                           answers, game], capture_output=True, text=True, check=False)
    with open(os.path.join(work, name + ".log"), "w", encoding="utf-8") as file:
        file.write(done.stdout + done.stderr)
    if done.returncode != 0:
        print(done.stdout[-4000:], done.stderr[-4000:])
        sys.exit(f"{name}: java ends with {done.returncode}")
    outputs.append(done.stdout.splitlines())

for line in outputs[1]:
    print(line[:300])
# the session has to have got everywhere, or two empty ones would be the same
text = "\n".join(outputs[1])
for part in ("login [0, null]", "load [0, null]", "event [1, 1, 5, First Key", "event [15, ", "event [17, ", "event [18, ",
             "lbEntries [7, 0, ", "lbEntries [10, -", "Looking at the test pattern", "Fastest Start"):
    if part not in text:
        sys.exit(f"the session has no \"{part}\"")
difference = list(difflib.unified_diff(*outputs, "old", "new", lineterm=""))
print("\n".join(difference))
print(f"{len(outputs[1])} lines, " + ("DIFFERENT" if difference else "the same"))
sys.exit(bool(difference))
