"""Spellz's pages as stomp3d scenes, in flat page positions: a silver-blue pedal printed in black and crimson and its slate
deck on the butcher-block desk (PEDAL), and the wide slate panel of its second functions (SHIFT). make_skin.py --scene
exports them, tools/stomp3d/bake.py bakes tools/chassis/ and tools/chassis_shift/.
The face keeps the places and kinds of controls of the pedal it is a study of; words, art and lettering are our own.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import random
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import art      # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

# ---- paint -------------------------------------------------------------------------------------------------------
SILVER = (140, 154, 164)            # the moth-grey blue powder
INK = art.INK
RED = art.RED
BONE = (236, 238, 242)              # words on the slate
SLATE = (44, 50, 62)                # the deck
MOTH = (172, 186, 210)              # headings on the deck
ROSE = (232, 92, 124)
RULE = (86, 94, 112)
GLASS = (10, 11, 15)
PILL, PILL_INK = (222, 228, 240), (20, 22, 30)

# ---- the pedal ----------------------------------------------------------------------------------------------------
PEDAL = (24, 38, 676, 570)
TOP_Y = 127
TOP = (("Filter", 220), ("Feedback", 364), ("Mix", 507))
BIG = (("Time", 122, 232), ("Color", 604, 232))
LOW = (("Rate", 291, 282), ("Depth", 435, 282))
D_TOP, D_BIG, D_LOW = 76, 98, 74
SUB = {"Filter": "ARP", "Feedback": "SWELL TIME", "Mix": "MIX MODE", "Time": "DIVISION", "Color": "TRIM", "Rate": "CHAOS", "Depth": "SHAPE"}
LEDS = dict(tap=(158, 428), on=(568, 428))
FOOT_X, FOOT_Y, FOOT_D = (124, 602), 518, 76
BUTTONS = (("Hold Mode", 260), ("LFO Sync", 314), ("Trails", 368), ("Half Clock", 420))
BUTTON_Y, BUTTON_D = 516, 26
WORD = (226, 378, 274, 66)          # x, y, w, h of the name
MARK = (363, 477, 92)
NOTE_R = 62
NOTE_A = (-124, -90, -58, -14, 82, 108)          # where the six signs sit round Time, degrees from 12 o'clock
TOP_JACKS = (222, 424, 522, 622)

# ---- the deck ----------------------------------------------------------------------------------------------------
DECK = (722, 14, 534, 600)
COLS = (821, 988, 1156)
RULES = (903, 1071)
ROWS = (219, 323, 427, 531)
HEAD_Y = 153
DECK_KNOB = 56
KX, VX = -50, 30
WIN_W, WIN_H = 90, 29
DIAL = (742, 34, 326, 92)
# ---- the second page ----------------------------------------------------------------------------------------------
WIDE = (24, 14, 1232, 600)
SCOLS = (178, 486, 794, 1102)
SRULES = (332, 640, 948)


def note_spot(i):
    a = math.radians(NOTE_A[i])
    x, y = BIG[0][1], BIG[0][2]
    return x + NOTE_R * 1.02 * math.sin(a), y - NOTE_R * (1.14 if abs(NOTE_A[i]) < 70 else .96) * math.cos(a)


def styles():
    cap = dict(shape="scallop", skirt=(8, 8, 10), cap_color=(214, 218, 224), cap_metal=1.0, cap_rough=.27, skirt_rough=.34,
               coat=.3, spin=.85, cap=.66, flutes=8, depth=.14)
    return {"big": dict(cap, height=.40), "case": dict(cap, height=.36),
            "deck": dict(cap, height=.27, cap=.64), "shift": dict(cap, height=.27, cap=.64)}


def _arc(d, cx, cy, r, a0, a1, fill, w=1.6):
    d.arc([cx - r, cy - r, cx + r, cy + r], a0 - 90, a1 - 90, fill=fill, width=w)


def _pedal(sc):
    pr, K, d = sc.print, stomp3d.K, sc.print.d
    t = dict(track=.6, bold=.25)
    # the fine sparkle in the powder coat
    rng = random.Random(162)
    px, py, pw, ph = PEDAL
    for _ in range(9000):
        x, y, r = rng.uniform(px + 7, px + pw - 7), rng.uniform(py + 7, py + ph - 7), rng.uniform(.35, .65)
        d.ellipse([x - r, y - r, x + r, y + r], fill=(194, 205, 213) if rng.random() < .55 else (118, 130, 140))
    # along the top edge
    d.ellipse([76, 57, 87, 68], outline=INK, width=1.6)
    d.line([(81.5, 54), (81.5, 62)], fill=INK, width=2)
    pr.text((112, 63), "9V DC", SEMI, 17.5, INK, **t)
    for x, up in ((TOP_JACKS[0], True), (TOP_JACKS[3], False)):
        s = -1 if up else 1
        d.polygon([(x - 7, 63 - 5 * s), (x + 7, 63 - 5 * s), (x, 63 + 7 * s)], fill=INK)
    pr.text((TOP_JACKS[1], 63), "STEREO", SEMI, 17.5, INK, **t)
    pr.text((TOP_JACKS[2], 63), "THRU L + R", SEMI, 17.5, INK, **t)
    # rules and arcs round the top row
    for name, x in TOP:
        col = RED if name == "Mix" else INK
        _arc(d, x, TOP_Y, 45, -122, 122, col)
    for x, l, r, col in ((220, "LPF", "HPF", INK), (507, "PAN", "NORM", RED)):
        pr.text((x - 61, TOP_Y + 26), l, SEMI, 18, col, **t)
        pr.text((x + 64, TOP_Y + 26), r, SEMI, 18, col, **t)
    for name, x in TOP:
        pr.text((x, 190), name.upper(), SEMI, 21, INK, **t)
        pr.text((x, 209), SUB[name], SEMI, 18, RED, **t)
    for name, x, y in BIG:
        pr.text((x, y + 72), name.upper(), SEMI, 22, INK, **t)
        pr.text((x, y + 92), SUB[name], SEMI, 18, RED, **t)
    for name, x, y in LOW:
        pr.text((x, y + 58), name.upper(), SEMI, 21, INK, **t)
        pr.text((x, y + 77), SUB[name], SEMI, 18, RED, **t)
    for i in range(6):
        x, y = note_spot(i)
        art.note(d, x, y, i)
        pr.note("note %d" % i, (x - 10, y - 10, x + 12, y + 9), None, RED)
    _arc(d, BIG[1][1], BIG[1][2], 58, -130, 130, INK)
    x, y = BIG[1][1], BIG[1][2]
    _arc(d, LOW[0][1], LOW[0][2], 44, -130, 130, INK, 1.2)
    x, y = LOW[1][1], LOW[1][2]
    _arc(d, x, y, 46, -100, 100, RED)
    for kind, a, r in ((0, -100, 57), (1, 0, 51), (2, 100, 57)):
        art.wave_box(d, x + r * math.sin(math.radians(a)), y - r * math.cos(math.radians(a)), kind)
    # stars, the letter on its way
    art.cluster(d, *LEDS["tap"], mirror=1, seed=3)
    art.cluster(d, *LEDS["on"], mirror=-1, seed=8)
    art.trail(d, [(46, 392), (92, 362), (168, 372), (232, 363), (300, 373), (362, 364), (452, 373), (512, 357), (560, 366)])
    art.bird(d, 626, 372, .92)
    for x, y, r, s in ((250, 364, 8, 71), (486, 360, 9, 72), (363, 349, 6, 73), (514, 462, 6, 74), (212, 470, 6, 75), (58, 372, 7, 76)):
        art.star(d, x, y, r, s, 1.3)
    # the name
    x, y, w, h = WORD
    black, red = art.word_masks(K, w, h)
    for mask, col in ((black, INK), (red, RED)):
        im = Image.new("RGBA", mask.size, col + (0,))
        im.putalpha(mask)
        pr.paste(im, x - 12, y)
    pr.note("SPELLZ", (x, y, x + w, y + h), None, INK, wide=True)
    pr.mark(gc_mark, *MARK, INK)
    # feet
    pr.text((158, 462), "TAP", SEMI, 21, INK, **t)
    pr.text((568, 462), "ENGAGE", SEMI, 21, INK, **t)
    pr.text((FOOT_X[0], 576), "HOLD FOR SWELL", SEMI, 18, INK, **t)
    pr.text((FOOT_X[1], 576), "ON / OFF", SEMI, 18, INK, **t)
    # the four buttons
    for (name, x), word, col in zip(BUTTONS, ("HOLD", "SYNC", "TRAILS", "HALF"), (RED, INK, INK, INK)):
        pr.text((x, 544), word, SEMI, 17.5, col, track=.3, bold=.25)
    d.line([(243, 556), (243, 566), (288, 566)], fill=INK, width=1.6)
    d.line([(392, 566), (437, 566), (437, 556)], fill=INK, width=1.6)
    pr.text((340, 567), "MODE KEYS", SEMI, 17.5, INK, **t)
    for y, word, col in ((531, "TRAILS", (20, 116, 196)), (553, "STANDARD", (208, 36, 114))):
        pr.text((540, y), word, SEMI, 17.5, INK, anchor="rm", **t)
        d.ellipse([545, y - 4.5, 554, y + 4.5], fill=col)


def _column_heads(pr, cols, rules, heads):
    for x, t in zip(cols, heads):
        pr.text((x, HEAD_Y), t, BOLD, 20, MOTH, track=2.4)
    for x in rules:
        pr.d.line([(x, HEAD_Y - 8), (x, 592)], fill=RULE, width=1.2)


def _labels(pr, widgets):
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, BONE, track=.6)


def _deck(sc, widgets):
    pr, d = sc.print, sc.print.d
    _column_heads(pr, COLS, RULES, ("ECHO", "COLOR + MOVE", "MOTION"))
    _labels(pr, widgets)
    x, y, w, h = DIAL
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS + (255,))
    pr.text((x + 58, y + 15), "REPEATS", SEMI, 17.5, MOTH, track=2)


def _shift(sc, widgets):
    pr, d = sc.print, sc.print.d
    _column_heads(pr, SCOLS, SRULES, ("FEET", "MODE KEYS", "WHERE THE LFO GOES", "SWELL + CARE"))
    _labels(pr, widgets)
    pr.text((60, 66), "SHIFT", BOLD, 34, BONE, anchor="lm", track=3)
    pr.text((62, 101), "the second hand of every knob", SEMI, 19, MOTH, anchor="lm", track=.6)
    for i, (x, y, r) in enumerate(((236, 56, 12), (262, 82, 7), (214, 40, 5), (290, 54, 6), (330, 90, 9), (352, 46, 5))):
        art.star(d, x, y, r, 40 + i, 1.4, MOTH)
    art.trail(d, [(368, 88), (420, 52), (482, 78), (528, 66)], MOTH)
    art.bird(d, 590, 66, .9)


def build(widgets, page="pedal"):
    if page == "shift":
        sc = stomp3d.Scene(slabs=[dict(id="wide", rect=list(WIDE), height=.40, radius=16, color=SLATE, finish="powder", bevel=.07)],
                           styles=styles(), camera=dict(zoom=.985, sy=-.010))
        _shift(sc, widgets)
    else:
        sc = stomp3d.Scene(
            slabs=[dict(id="pedal", rect=list(PEDAL), height=.80, radius=20, color=SILVER, finish="powder", finish_opts=dict(bump=.30, scale=110), bevel=.07, collars=TOP_JACKS),
                   dict(id="deck", rect=list(DECK), height=.40, radius=16, color=SLATE, finish="powder", bevel=.07)],
            styles=styles(), camera=dict(zoom=.985, sy=-.010))
        _pedal(sc)
        _deck(sc, widgets)
        x, y, w, h = DIAL
        sc.screen(x + w / 2, y + h / 2, w, h, (92, 98, 112), bezel=5, height=.05, metal=.8, rough=.35, radius=9)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(90, 98, 118), key=(52, 58, 72))
    return sc
