"""Makes a cheat database in the format of usrcheat.dat, for the tests.

It has "R4 CheatCode", the version and a title, then from 0x100 an index of 16
bytes for each game (its code, the CRC of its header without the last step, and
where its record is), ended by an empty one. A record has the game's name, the
number of its folders and cheats, eight more words, and then those.
"""
import struct
import zlib


def words(text):
    return text + b"\0" * (-len(text) % 4)


def names(name, note):
    return words(name.encode("utf-8") + b"\0" + note.encode("utf-8") + b"\0")


def cheat(name, codes, note="", enabled=False):
    body = names(name, note) + struct.pack(f"<I{len(codes)}I", len(codes), *codes)
    return struct.pack("<I", len(body) // 4 | (1 << 24 if enabled else 0)) + body


def folder(name, cheats, only_one=False, note=""):
    head = struct.pack("<I", len(cheats) | (0x11000000 if only_one else 0x10000000)) + names(name, note)
    return [head, *cheats]


def record(title, items):
    """The items are those of folder(), and cheats without one."""
    head = title.encode("utf-8") + b"\0"
    head += b"\0" * (-len(head) % 4)
    return head + struct.pack("<9I", len(items), *[0] * 8) + b"".join(items)


def database(games):
    """games: (code of four letters, header's CRC, record)"""
    games = sorted(games)
    out = bytearray(0x100)
    out[:12] = b"R4 CheatCode"
    struct.pack_into("<I", out, 12, 0x100)
    out[16:24] = b"For test"
    struct.pack_into("<I", out, 0x50, 1)
    offset = 0x100 + 16 * (len(games) + 1)
    for code, crc, data in games:
        out += struct.pack("<4s3I", code, crc, offset, 0)
        offset += len(data)
    return bytes(out) + bytes(16) + b"".join(data for _, _, data in games)


def key_of(rom):
    with open(rom, "rb") as file:
        header = file.read(0x200)
    return header[12:16], zlib.crc32(header) ^ 0xffffffff
