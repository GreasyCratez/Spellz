"""art.py - what is printed on Spellz, drawn from code: the tall name cut by a crimson glitch band, hand-drawn eight-point
stars, a folded paper bird with a letter flying through them, note signs and wave signs. All our own drawing, in flat page
pixels; fixed seeds. MIT, (c) 2026 GreasyCratez."""
import math
import random

from PIL import Image, ImageChops, ImageDraw

INK = (20, 21, 28)
RED = (108, 0, 30)


def star(d, x, y, r, seed, width=1.5, fill=INK):
    """An eight-point star drawn by hand: uneven points, an open outline."""
    rng = random.Random(seed)
    turn = rng.uniform(-.25, .25)
    pts = []
    for i in range(16):
        a = turn + i * math.pi / 8 + rng.uniform(-.06, .06)
        q = r * (rng.uniform(.86, 1.14) if i % 2 == 0 else rng.uniform(.38, .50))
        if i % 4 == 2:
            q *= .82
        pts.append((x + q * math.cos(a), y + q * math.sin(a)))
    d.line(pts + [pts[0]], fill=fill, width=width)


# the stars round the two lamps: (dx, dy, radius), from the lamp
CLUSTER_L = ((19, -47, 14), (-18, -30, 8), (-51, -34, 9), (-76, -15, 6), (-44, -12, 5), (38, -12, 8), (46, 13, 7), (-66, 6, 5), (-2, -52, 6), (-68, 36, 5), (58, -46, 7))


def cluster(d, x, y, mirror=1, seed=3):
    for i, (dx, dy, r) in enumerate(CLUSTER_L):
        star(d, x + mirror * dx, y + dy, r, seed * 31 + i, 1.5 if r > 7 else 1.3)


def bird(d, x, y, s=1.0):
    """A folded paper bird flying right to left is a letter on its way: facets outlined, one wing in crimson, a sealed
    envelope in its beak. (x, y) = the middle of the body."""
    q = lambda pts: [(x + a * s, y + b * s) for a, b in pts]  # noqa: E731
    d.polygon(q([(-4, 0), (8, -27), (20, -1)]), fill=RED)                                     # far wing
    d.polygon(q([(-24, 2), (4, -5), (27, 1), (4, 9)]), fill=(236, 238, 242))                   # body
    d.polygon(q([(-2, 0), (-13, -30), (17, -1)]), fill=(236, 238, 242))                        # near wing
    for path in ([(-24, 2), (4, -5), (27, 1), (4, 9), (-24, 2)], [(-2, 0), (-13, -30), (17, -1)], [(-13, -30), (6, -2)], [(4, -5), (4, 9)],
                 [(27, 1), (42, -13), (25, -3)], [(-24, 2), (-36, -8), (-30, -9)]):
        d.line(q(path), fill=INK, width=1.6)
    ex = [(-52, -6), (-34, -10), (-31, 3), (-49, 7)]
    d.polygon(q(ex), fill=(236, 238, 242))
    d.line(q(ex + [ex[0]]), fill=INK, width=1.6)
    d.line(q([(-52, -6), (-42, 1), (-34, -10)]), fill=INK, width=1.3)
    d.ellipse(q([(-45, -1), (-39, 5)]), fill=RED)


def trail(d, pts, fill=INK):
    """A dotted flight path through the points (a smooth curve)."""
    def cr(p0, p1, p2, p3, t):
        return tuple(.5 * (2 * p1[i] + (-p0[i] + p2[i]) * t + (2 * p0[i] - 5 * p1[i] + 4 * p2[i] - p3[i]) * t * t + (-p0[i] + 3 * p1[i] - 3 * p2[i] + p3[i]) * t ** 3) for i in (0, 1))
    p = [pts[0]] + list(pts) + [pts[-1]]
    line = [cr(p[i - 1], p[i], p[i + 1], p[i + 2], t / 40) for i in range(1, len(p) - 2) for t in range(40)]
    run = 0.0
    for a, b in zip(line, line[1:]):
        run += math.hypot(b[0] - a[0], b[1] - a[1])
        if run >= 9:
            run = 0
            d.ellipse([b[0] - 1.3, b[1] - 1.3, b[0] + 1.3, b[1] + 1.3], fill=fill)


# ---- the name: tall condensed heavy capitals, drawn as shapes -----------------------------------------------------
# each letter on a 40 x 100 cell; stem 14, cross bar 16
def _letter(ch):
    S, B = 14.5, 16
    if ch == "S":
        return [[(3, 0), (37, 0), (41, 5), (41, 31), (27, 31), (27, B), (15, B), (15, 39), (41, 49), (41, 95), (37, 100), (3, 100), (-1, 95), (-1, 67), (13, 67), (13, 84), (27, 84), (27, 61), (-1, 50), (-1, 5)]], []
    if ch == "P":
        return [[(0, 0), (35, 0), (41, 6), (41, 56), (35, 62), (S, 62), (S, 100), (0, 100)]], [[(S, B), (27, B), (27, 46), (S, 46)]]
    if ch == "E":
        return [[(0, 0), (38, 0), (38, B), (S, B), (S, 42), (33, 42), (33, 58), (S, 58), (S, 84), (38, 84), (38, 100), (0, 100)]], []
    if ch == "L":
        return [[(0, 0), (S + 1, 0), (S + 1, 83), (38, 83), (38, 100), (0, 100)]], []
    return [[(0, 0), (40, 0), (40, 15), (18, 83), (40, 83), (40, 100), (0, 100), (0, 85), (22, 17), (0, 17)]], []             # Z


def word_masks(k, w, h, text="SPELLZ", gap=6.5):
    """(black mask, red mask), both "L" at k x the size (w, h) plus 12 px of room each side."""
    pad = 12
    size = (int((w + 2 * pad) * k), int(h * k))
    cell = (w - gap * (len(text) - 1)) / len(text)
    m = Image.new("L", size, 0)
    d = ImageDraw.Draw(m)
    for i, ch in enumerate(text):
        out, holes = _letter(ch)
        ox = pad + i * (cell + gap)
        for poly in out:
            d.polygon([((ox + u * cell / 40) * k, v * h / 100 * k) for u, v in poly], fill=255)
        for poly in holes:
            d.polygon([((ox + u * cell / 40) * k, v * h / 100 * k) for u, v in poly], fill=0)
    # the glitch: a band through the middle slides sideways and turns crimson; slanted slivers run on through the gaps
    y0, y1 = int(h * .43 * k), int(h * .66 * k)
    band = m.crop((0, y0, size[0], y1))
    moved = Image.new("L", band.size, 0)
    moved.paste(band, (int(7 * k), 0))
    red = Image.new("L", size, 0)
    red.paste(moved, (0, y0))
    black = m.copy()
    ImageDraw.Draw(black).rectangle([0, y0 - int(1.6 * k), size[0], y1 + int(1.6 * k)], fill=0)
    rd = ImageDraw.Draw(red)
    mid = (y0 + y1) / 2
    x = pad - 6.0
    i = 0
    while x < pad + w + 4:
        top = i % 2 == 0
        a, b = (y0, mid) if top else (mid, y1)
        rd.polygon([(x * k, b), ((x + 6) * k, a), ((x + 19) * k, a), ((x + 13) * k, b)], fill=255)
        x += 15.5
        i += 1
    return black, red


def note(d, x, y, i, fill=RED):
    """The six delay divisions, from 1/8 triplet to 1/2, about 18 px high."""
    head = lambda cx, cy, open_=False: (d.ellipse([cx - 3.6, cy - 2.8, cx + 3.6, cy + 2.8], fill=None if open_ else fill, outline=fill, width=1.7))  # noqa: E731
    stem = lambda cx, cy, h=15: d.line([(cx + 3, cy), (cx + 3, cy - h)], fill=fill, width=1.7)  # noqa: E731
    by = y + 6
    if i in (0, 2):                                          # triplets: three beamed (eighths), three with a bracket (quarters)
        for j in (-1, 0, 1):
            head(x + j * 9 - 1, by)
            stem(x + j * 9 - 1, by, 13)
        if i == 0:
            d.line([(x - 7, by - 13), (x + 11, by - 13)], fill=fill, width=3)
        else:
            d.line([(x - 8, by - 15), (x - 8, by - 18), (x + 12, by - 18), (x + 12, by - 15)], fill=fill, width=1.5)
        return
    head(x - 2, by, i == 5)
    if i == 5:
        d.ellipse([x - 6.2, by - 3.2, x + 2.2, by + 3.2], outline=fill, width=2.6)
    stem(x - 2, by, 17)
    if i in (1, 3):                                          # a flag
        d.line([(x + 1, by - 17), (x + 8, by - 11), (x + 7, by - 5)], fill=fill, width=2.2)
    if i == 3:                                               # dotted
        d.ellipse([x + 7, by - 1.6, x + 10.6, by + 2], fill=fill)


def wave_box(d, x, y, kind, fill=RED):
    """A small filled tag with a wave cut out of it: 0 sine, 1 square, 2 triangle."""
    d.rounded_rectangle([x - 12, y - 8, x + 12, y + 8], radius=2, fill=fill)
    cut = (214, 220, 230)
    if kind == 0:
        pts = [(x - 8 + t, y - 4.6 * math.sin(t / 16 * 2 * math.pi)) for t in range(17)]
    elif kind == 1:
        pts = [(x - 8, y + 4), (x - 8, y - 4), (x, y - 4), (x, y + 4), (x + 8, y + 4), (x + 8, y - 4)]
    else:
        pts = [(x - 8, y), (x - 4, y - 4.6), (x + 4, y + 4.6), (x + 8, y)]
    d.line(pts, fill=cut, width=1.8)
