#!/usr/bin/env python3
"""Makes an ordinary font with one weight out of a variable TrueType font.

    font_instance.py VARIABLE.ttf WEIGHT OUTPUT.ttf

The app's fonts are variable, and their default weight is the thinnest one.
Dear ImGui draws with stb_truetype, which knows only the default, so the menu
would have hair-thin letters. This applies the font's own variations (fvar,
avar and gvar) for the weight to every outline and advance width and leaves the
rest of the file out. Only Python's standard library is needed.
"""
import struct
import sys

KEEP = (b"OS/2", b"cmap", b"glyf", b"head", b"hhea", b"hmtx", b"loca", b"maxp", b"name", b"post")

ON_CURVE, X_SHORT, Y_SHORT, REPEAT, X_SAME, Y_SAME, OVERLAP = 1, 2, 4, 8, 16, 32, 64
ARGS_ARE_WORDS, ARGS_ARE_XY, HAS_SCALE, MORE, HAS_XY_SCALE, HAS_2X2 = 1, 2, 8, 0x20, 0x40, 0x80
INSTRUCTIONS = 0x100


def tables(data):
    count = struct.unpack_from(">H", data, 4)[0]
    found = {}
    for i in range(count):
        tag, _, offset, length = struct.unpack_from(">4s3I", data, 12 + i * 16)
        found[tag] = data[offset:offset + length]
    return found


def f2dot14(data, offset):
    return struct.unpack_from(">h", data, offset)[0] / 16384


def normalized(font, weight):
    """The weight as the variations count it: 0 is the default, 1 the most."""
    fvar = font[b"fvar"]
    axes, _, count, size = struct.unpack_from(">4H", fvar, 4)
    if count != 1 or fvar[axes:axes + 4] != b"wght":
        raise ValueError("the font has another axis than its weight")
    low, default, high = (v / 65536 for v in struct.unpack_from(">3i", fvar, axes + 4))
    if not low <= weight <= high:
        raise ValueError(f"the weight goes from {low:g} to {high:g}")
    value = 0 if weight == default else (weight - default) / (high - default if weight > default else default - low)
    avar = font.get(b"avar")
    if avar:
        points = [(f2dot14(avar, 10 + i * 4), f2dot14(avar, 12 + i * 4))
                  for i in range(struct.unpack_from(">H", avar, 8)[0])]
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            if x0 <= value <= x1 and x1 > x0:
                value = y0 + (y1 - y0) * (value - x0) / (x1 - x0)
                break
    return round(value * 16384) / 16384


# --- outlines ---

class Glyph:
    """`points` are an outline's, or a composite glyph's component places."""

    def __init__(self, data):
        self.points, self.ends, self.flags, self.components = [], [], [], []
        self.header = data[:10]
        if not data:
            return
        contours = struct.unpack_from(">h", data)[0]
        if contours >= 0:
            self.simple(data, contours)
        else:
            self.composite(data)

    def simple(self, data, contours):
        self.ends = list(struct.unpack_from(f">{contours}H", data, 10))
        at = 10 + contours * 2
        at += 2 + struct.unpack_from(">H", data, at)[0]
        count = self.ends[-1] + 1 if self.ends else 0
        while len(self.flags) < count:
            flag = data[at]
            at += 1
            repeat = 1
            if flag & REPEAT:
                repeat += data[at]
                at += 1
            self.flags += [flag] * repeat
        axes = []
        for short, same in ((X_SHORT, X_SAME), (Y_SHORT, Y_SAME)):
            value, values = 0, []
            for flag in self.flags:
                if flag & short:
                    value += data[at] if flag & same else -data[at]
                    at += 1
                elif not flag & same:
                    value += struct.unpack_from(">h", data, at)[0]
                    at += 2
                values.append(value)
            axes.append(values)
        self.points = list(zip(*axes))

    def composite(self, data):
        at, more = 10, True
        while more:
            flags, glyph = struct.unpack_from(">2H", data, at)
            at += 4
            if not flags & ARGS_ARE_XY:
                raise ValueError("a component is placed by points")
            words = flags & ARGS_ARE_WORDS
            place = struct.unpack_from(">2h" if words else ">2b", data, at)
            at += 4 if words else 2
            size = 2 if flags & HAS_SCALE else 4 if flags & HAS_XY_SCALE else 8 if flags & HAS_2X2 else 0
            self.components.append((flags & ~(ARGS_ARE_WORDS | MORE | INSTRUCTIONS), glyph, data[at:at + size]))
            self.points.append(place)
            at += size
            more = flags & MORE

    def bytes(self, bounds):
        if self.components:
            out = [struct.pack(">5h", -1, *bounds)]
            for i, ((flags, glyph, scale), place) in enumerate(zip(self.components, self.points)):
                flags |= ARGS_ARE_WORDS | (MORE if i + 1 < len(self.components) else 0)
                out.append(struct.pack(">2H2h", flags, glyph, *place) + scale)
            return b"".join(out)
        if not self.points:
            return b""
        flags, xs, ys, last = bytearray(), bytearray(), bytearray(), (0, 0)
        for i, (point, old) in enumerate(zip(self.points, self.flags)):
            flag = old & (ON_CURVE | (OVERLAP if i == 0 else 0))
            for axis, (short, same, out) in enumerate(((X_SHORT, X_SAME, xs), (Y_SHORT, Y_SAME, ys))):
                delta = point[axis] - last[axis]
                if delta == 0:
                    flag |= same
                elif abs(delta) < 256:
                    flag |= short | (same if delta > 0 else 0)
                    out.append(abs(delta))
                else:
                    out += struct.pack(">h", delta)
            flags.append(flag)
            last = point
        return (struct.pack(">5h", len(self.ends), *bounds) + struct.pack(f">{len(self.ends)}H", *self.ends)
                + b"\0\0" + flags + xs + ys)


# --- variations ---

def packed_points(data, at, total):
    """(the point numbers, the place behind them)"""
    count = data[at]
    at += 1
    if count & 0x80:
        count = (count & 0x7f) << 8 | data[at]
        at += 1
    if count == 0:
        return list(range(total)), at
    points, value = [], 0
    while len(points) < count:
        control = data[at]
        at += 1
        for _ in range((control & 0x7f) + 1):
            if control & 0x80:
                value += struct.unpack_from(">H", data, at)[0]
                at += 2
            else:
                value += data[at]
                at += 1
            points.append(value)
    return points, at


def packed_deltas(data, at, count):
    deltas = []
    while len(deltas) < count:
        control = data[at]
        at += 1
        run = (control & 0x3f) + 1
        if control & 0x80:
            deltas += [0] * run
        elif control & 0x40:
            deltas += struct.unpack_from(f">{run}h", data, at)
            at += run * 2
        else:
            deltas += struct.unpack_from(f">{run}b", data, at)
            at += run
    return deltas, at


def between(value, first, second, first_delta, second_delta):
    """The delta of a point from those of the nearest points that have one."""
    if first == second:
        return first_delta if first_delta == second_delta else 0
    if first > second:
        first, second, first_delta, second_delta = second, first, second_delta, first_delta
    if value <= first:
        return first_delta
    if value >= second:
        return second_delta
    return first_delta + (second_delta - first_delta) * (value - first) / (second - first)


def spread(glyph, known):
    """Deltas for all of an outline's points from those of some."""
    deltas, start = dict(known), 0
    for end in glyph.ends:
        have = [i for i in range(start, end + 1) if i in known]
        for n, first in enumerate(have):
            second = have[(n + 1) % len(have)]
            i = first
            while True:
                i = i + 1 if i < end else start
                if i == second:
                    break
                deltas[i] = tuple(between(glyph.points[i][axis], glyph.points[first][axis], glyph.points[second][axis],
                                          known[first][axis], known[second][axis]) for axis in (0, 1))
        start = end + 1
    return deltas


def scalar(peak, low, high, value):
    if peak == 0:
        return 1
    if not low < value < high and value != peak:
        return 0
    if value == peak:
        return 1
    return (value - low) / (peak - low) if value < peak else (high - value) / (high - peak)


def variations(gvar, number, glyph, value):
    """What to add to the glyph's points and its 4 phantom points."""
    axes, shared_count, shared_at, count, flags, data_at = struct.unpack_from(">2HI2HI", gvar, 4)
    if axes != 1 or number >= count:
        raise ValueError("gvar does not fit the font")
    if flags & 1:
        start, end = struct.unpack_from(">2I", gvar, 20 + number * 4)
    else:
        start, end = (v * 2 for v in struct.unpack_from(">2H", gvar, 20 + number * 2))
    total = len(glyph.points) + 4
    sums = [[0.0, 0.0] for _ in range(total)]
    if start == end:
        return sums
    data = gvar[data_at + start:data_at + end]
    tuples, at = struct.unpack_from(">2H", data)
    shared = None
    if tuples & 0x8000:
        shared, at = packed_points(data, at, total)
    header = 4
    for _ in range(tuples & 0xfff):
        size, index = struct.unpack_from(">2H", data, header)
        header += 4
        if index & 0x8000:
            peak = f2dot14(data, header)
            header += 2
        else:
            if index & 0xfff >= shared_count:
                raise ValueError("gvar has a bad tuple")
            peak = f2dot14(gvar, shared_at + (index & 0xfff) * 2)
        low, high = min(peak, 0), max(peak, 0)
        if index & 0x4000:
            low, high = f2dot14(data, header), f2dot14(data, header + 2)
            header += 4
        part, at = at, at + size
        factor = scalar(peak, low, high, value)
        if factor == 0:
            continue
        points = shared
        if index & 0x2000:
            points, part = packed_points(data, part, total)
        xs, part = packed_deltas(data, part, len(points))
        ys, part = packed_deltas(data, part, len(points))
        deltas = {p: (x, y) for p, x, y in zip(points, xs, ys)}
        if glyph.ends:
            deltas = spread(glyph, deltas)
        for point, (x, y) in deltas.items():
            sums[point][0] += x * factor
            sums[point][1] += y * factor
    return sums


# --- the new font ---

def rounded(value):
    return int(value + 0.5) if value >= 0 else -int(-value + 0.5)


def outline(glyphs, number, depth=0):
    """All the points of a glyph with those of its components."""
    glyph = glyphs[number]
    if not glyph.components:
        return glyph.points
    if depth > 8:
        raise ValueError("components without an end")
    points = []
    for (_, part, scale), (dx, dy) in zip(glyph.components, glyph.points):
        numbers = [f2dot14(scale, i) for i in range(0, len(scale), 2)]
        a, b, c, d = {0: (1, 0, 0, 1), 1: (*numbers, 0, 0, *numbers), 2: (numbers[0], 0, 0, numbers[-1]) if numbers else (),
                      4: tuple(numbers)}[len(numbers)]
        points += [(x * a + y * c + dx, x * b + y * d + dy) for x, y in outline(glyphs, part, depth + 1)]
    return points


def instance(data, weight):
    font = tables(data)
    value = normalized(font, weight)
    count = struct.unpack_from(">H", font[b"maxp"], 4)[0]
    if struct.unpack_from(">h", font[b"head"], 50)[0]:
        places = struct.unpack(f">{count + 1}I", font[b"loca"][:(count + 1) * 4])
    else:
        places = [v * 2 for v in struct.unpack(f">{count + 1}H", font[b"loca"][:(count + 1) * 2])]
    metrics = struct.unpack_from(">H", font[b"hhea"], 34)[0]
    advances = [struct.unpack_from(">H", font[b"hmtx"], min(i, metrics - 1) * 4)[0] for i in range(count)]

    glyphs = [Glyph(font[b"glyf"][places[i]:places[i + 1]]) for i in range(count)]
    for i, glyph in enumerate(glyphs):
        sums = variations(font[b"gvar"], i, glyph, value)
        glyph.points = [(rounded(x + dx), rounded(y + dy)) for (x, y), (dx, dy) in zip(glyph.points, sums)]
        left, right = sums[-4], sums[-3]
        advances[i] = max(0, advances[i] + rounded(right[0] - left[0]))

    outlines, places, used, metric = [], [0], 0, []
    for i, glyph in enumerate(glyphs):
        points = outline(glyphs, i)
        xs, ys = [rounded(p[0]) for p in points] or [0], [rounded(p[1]) for p in points] or [0]
        bounds = (min(xs), min(ys), max(xs), max(ys))
        written = glyph.bytes(bounds) if glyph.points else b""
        written += b"\0" * (-len(written) % 4)
        outlines.append(written)
        used += len(written)
        places.append(used)
        metric.append(struct.pack(">Hh", advances[i], bounds[0]))

    font[b"glyf"], font[b"hmtx"] = b"".join(outlines), b"".join(metric)
    font[b"loca"] = struct.pack(f">{count + 1}I", *places)
    head, hhea, os2 = (bytearray(font[tag]) for tag in (b"head", b"hhea", b"OS/2"))
    struct.pack_into(">I", head, 8, 0)
    struct.pack_into(">h", head, 50, 1)
    struct.pack_into(">H", hhea, 10, max(advances))
    struct.pack_into(">H", hhea, 34, count)
    struct.pack_into(">H", os2, 4, int(weight))
    font[b"head"], font[b"hhea"], font[b"OS/2"] = bytes(head), bytes(hhea), bytes(os2)
    return build({tag: font[tag] for tag in KEEP if tag in font})


def checksum(data):
    data += b"\0" * (-len(data) % 4)
    return sum(struct.unpack(f">{len(data) // 4}I", data)) & 0xffffffff


def build(font):
    power = len(font).bit_length() - 1
    out = bytearray(struct.pack(">I4H", 0x10000, len(font), 16 << power, power, len(font) * 16 - (16 << power)))
    offset, body, head = 12 + 16 * len(font), bytearray(), 0
    for tag, data in sorted(font.items()):
        if tag == b"head":
            head = offset
        out += struct.pack(">4s3I", tag, checksum(data), offset, len(data))
        padded = data + b"\0" * (-len(data) % 4)
        body += padded
        offset += len(padded)
    out += body
    struct.pack_into(">I", out, head + 8, (0xb1b0afba - checksum(bytes(out))) & 0xffffffff)
    return bytes(out)


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    with open(sys.argv[1], "rb") as file:
        data = file.read()
    result = instance(data, float(sys.argv[2]))
    with open(sys.argv[3], "wb") as file:
        file.write(result)
    return 0


if __name__ == "__main__":
    sys.exit(main())
