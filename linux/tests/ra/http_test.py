#!/usr/bin/env python3
"""Runs http.cpp, which is libcurl's side of ra.h, against a server on this machine."""
import socket
import subprocess
import sys
import time

from fake_server import Server


class Plain(Server):
    """Answers that have nothing to do with RetroAchievements."""

    def answer(self, kind, values):
        if kind == "/redirect":
            return 302, "text/plain", b"/hello"
        if kind == "/away":
            return 302, "text/plain", b"https://127.0.0.1:1/hello"
        if kind == "/file":
            return 302, "text/plain", b"file:///etc/passwd"
        if kind == "/large":
            return 200, "text/plain", b"x" * (17 << 20)
        if kind == "/missing":
            return 404, "text/plain", b"not here"
        if kind == "/empty":
            return 200, "text/plain", b""
        return 200, "text/plain", ("hello " + "&".join(f"{k}={v}" for k, v in values.items())).encode()


server = Plain()
server.mode = {"/hang": "hang", "/drop": "drop"}
# a port that nobody listens to
with socket.socket() as closed:
    closed.bind(("127.0.0.1", 0))
    began = time.monotonic()
    code = subprocess.run([sys.argv[1], server.host, f"http://127.0.0.1:{closed.getsockname()[1]}"],
                          check=False, timeout=120, capture_output=True, text=True)
print(code.stdout + code.stderr, f"{time.monotonic() - began:.1f} s")
failures = []
left = subprocess.run([sys.argv[1], server.host, "", "leave"], check=False, timeout=30, capture_output=True, text=True)
print(left.stdout + left.stderr)
if left.returncode != 0 or "left with" not in left.stdout:
    failures.append(f"an end with a request that is open gives {left.returncode}")
if code.returncode != 0:
    failures.append(f"it ends with {code.returncode}")
if "SECRET" in code.stdout + code.stderr:
    failures.append("a request is in the log")
posts = [item for item in server.requests if item[0] == "/post"]
if len(posts) != 1 or posts[0][1] != {"t": "SECRET", "a": "1"} \
        or posts[0][2].get("Content-Type") != "application/x-www-form-urlencoded" \
        or posts[0][2].get("User-Agent") != "Test/1 clause":
    failures.append(f"what was posted: {posts}")
server.stop()
print("ra-http: " + ("FAILED: " + "; ".join(failures) if failures else "all right"))
sys.exit(bool(failures))
