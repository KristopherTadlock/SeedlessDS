"""A server of RetroAchievements for the tests, on this machine only.

It knows one person, one game and what rcheevos' client asks for. The words
are made up; so are the pictures.
"""
import hashlib
import json
import socket
import struct
import threading
import time
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs

USER, PASSWORD, TOKEN = "Kim", "not-a-real-password", "TOKEN0123456789ab"
GAME = 4711


def png(side, color):
    """A picture of one colour."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = b"".join(b"\0" + bytes(color) * side for _ in range(side))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", side, side, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def nds_hash(path):
    """What rcheevos calls the game: rc_hash_nintendo_ds()."""
    with open(path, "rb") as file:
        data = file.read()
    offset9, _, _, size9 = struct.unpack_from("<4I", data, 0x20)
    offset7, _, _, size7 = struct.unpack_from("<4I", data, 0x30)
    icon = struct.unpack_from("<I", data, 0x68)[0]
    return hashlib.md5(data[:0x160] + data[offset9:offset9 + size9] + data[offset7:offset7 + size7]
                       + data[icon:icon + 0xA00].ljust(0xA00, b"\0")).hexdigest()


class Server:
    """`achievements` is a list of (id, title, points, condition). `mode` says
    what happens to a request: "answer", "hang" (it is taken and gets nothing)
    or "drop" (the connection is closed)."""

    def __init__(self, game_hash="", achievements=(), port=0):
        self.hash = game_hash
        self.achievements = achievements
        self.unlocked = set()
        self.requests = []          # (kind, parameters, headers)
        self.mode = {}              # by kind; "" for all others
        self.ended = threading.Event()
        server = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *_):
                pass

            def do_GET(self):
                server.take(self, "")

            def do_POST(self):
                server.take(self, self.rfile.read(int(self.headers.get("Content-Length", 0))).decode())

        class Http(ThreadingHTTPServer):
            daemon_threads = True
            allow_reuse_address = True

            def handle_error(self, *_):
                pass  # the other side may go at any time

        self.http = Http(("127.0.0.1", port), Handler)
        self.port = self.http.server_address[1]
        self.host = f"http://127.0.0.1:{self.port}"
        self.thread = threading.Thread(target=self.http.serve_forever, args=(0.05,), daemon=True)
        self.thread.start()

    def stop(self):
        self.ended.set()
        self.http.shutdown()
        self.http.server_close()

    def count(self, kind):
        return sum(1 for item in self.requests if item[0] == kind)

    def wait_for(self, kind, count=1, seconds=30):
        end = time.monotonic() + seconds
        while time.monotonic() < end and self.count(kind) < count:
            time.sleep(0.02)
        return self.count(kind) >= count

    def take(self, handler, body):
        path, _, query = handler.path.partition("?")
        values = {key: value[0] for key, value in parse_qs(body or query, keep_blank_values=True).items()}
        kind = values.get("r", path)
        self.requests.append((kind, values, dict(handler.headers)))
        mode = self.mode.get(kind, self.mode.get("", "answer"))
        if mode == "hang":
            self.ended.wait(60)
            mode = "drop"
        if mode == "drop":
            handler.connection.shutdown(socket.SHUT_RDWR)
            handler.close_connection = True
            return
        status, content, data = self.answer(kind, values)
        handler.send_response(status)
        handler.send_header("Content-Type", content)
        handler.send_header("Content-Length", str(len(data)))
        if status == 302:
            handler.send_header("Location", data.decode())
        handler.end_headers()
        handler.wfile.write(data)

    def answer(self, kind, values):
        if kind.startswith(("/Badge/", "/UserPic/", "/Images/")):
            color = {"/Badge/": (40, 160, 255), "/UserPic/": (255, 90, 160), "/Images/": (90, 220, 90)}
            return 200, "image/png", png(64, color[kind[:kind.index("/", 1) + 1]])
        status, data = self.api(kind, values)
        return status, "application/json", json.dumps(data).encode()

    def api(self, kind, v):
        if kind == "login2":
            if v.get("u") != USER or (v.get("p") != PASSWORD and v.get("t") != TOKEN):
                return 401, {"Success": False, "Code": "invalid_credentials",
                             "Error": "Invalid user/password combination. Please try again."}
            return 200, {"Success": True, "User": USER, "AccountType": "Registered", "Token": TOKEN, "Score": 1234,
                         "SoftcoreScore": 56, "Messages": 0, "AvatarUrl": self.host + "/UserPic/Kim.png"}
        if kind == "lbinfo":
            return 200, {"Success": True, "LeaderboardData": {
                "LBID": 21, "LBFormat": "VALUE", "LowerIsBetter": 1, "LBTitle": "Fastest Start", "LBDesc": "Be quick",
                "LBMem": "", "GameID": GAME, "LBAuthor": "Kim", "LBCreated": "2026-01-01 00:00:00",
                "LBUpdated": "2026-01-01 00:00:00", "TotalEntries": 1,
                "Entries": [{"User": USER, "Rank": 1, "Index": 1, "Score": 7, "DateSubmitted": 1700000000,
                             "AvatarUrl": self.host + "/UserPic/Kim.png"}]}}
        if v.get("u") != USER or v.get("t") != TOKEN:
            return 401, {"Success": False, "Code": "invalid_credentials", "Error": "Not signed in."}
        if kind == "achievementsets":
            if v.get("m") != self.hash:
                return 404, {"Success": False, "Code": "not_found", "Error": "Unknown game."}
            return 200, {
                "Success": True, "GameId": GAME, "Title": "Smoke Test", "ConsoleId": 18,
                "ImageIconUrl": self.host + "/Images/1.png", "RichPresenceGameId": GAME,
                "RichPresencePatch": "Display:\r\nLooking at the test pattern\r\n",
                "Sets": [{
                    "AchievementSetId": 1, "GameId": GAME, "Title": "", "Type": "core",
                    "ImageIconUrl": self.host + "/Images/1.png",
                    "Achievements": [{
                        "ID": number, "Title": title, "Description": f"About {title}", "Flags": 3, "Points": points,
                        "MemAddr": condition, "Author": "Kim", "BadgeName": str(number), "Created": 1700000000,
                        "Modified": 1700000000, "Type": None, "Rarity": 50.0, "RarityHardcore": 25.0,
                        "BadgeURL": f"{self.host}/Badge/{number}.png",
                        "BadgeLockedURL": f"{self.host}/Badge/{number}_lock.png",
                    } for number, title, points, condition in self.achievements],
                    "Leaderboards": [{"ID": 21, "Title": "Fastest Start", "Description": "Be quick",
                                      "Mem": "STA:0xH10=1::CAN:0xH10=2::SUB:0xH10=3::VAL:0xH11", "Format": "VALUE",
                                      "LowerIsBetter": True, "Hidden": False}],
                }]}
        if kind == "startsession":
            return 200, {"Success": True, "ServerNow": int(time.time()), "HardcoreUnlocks": [],
                         "Unlocks": [{"ID": number, "When": 1700000000} for number in sorted(self.unlocked)]}
        if kind == "ping":
            return 200, {"Success": True}
        if kind == "awardachievement":
            number = int(v["a"])
            points = {item[0]: item[2] for item in self.achievements}[number]
            self.unlocked.add(number)
            return 200, {"Success": True, "Score": 1234, "SoftcoreScore": 56 + points, "AchievementID": number,
                         "AchievementsRemaining": len(self.achievements) - len(self.unlocked)}
        return 404, {"Success": False, "Error": "Unknown request."}
