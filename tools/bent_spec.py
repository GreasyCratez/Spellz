"""bent_spec.py - Spellz's BENT page: what goes on the bucket board (drawn by tools/bent_board.py, the family's shared
board; this file only says what is on this plugin's board).

The board is the delay's workings with the lid off: a crystal clock in the middle drives two bucket chips, left and right,
and the sound goes round them. The bends:
  SKIP    the clock drops a gear now and then   -> the echoes fall a fifth or an octave and climb back
  STARVE  a sagging battery                     -> loud notes pull the pitch down, the level pumps
  BLEED   the clock leaks into the signal       -> whine, breathing repeats
  RUST    a dirty contact                       -> crackle and short drop-outs
  STUCK   a run of buckets stops taking charge  -> fragments hang and stutter
  FLIP    the two chips are wired across        -> the sides swap, upside down
  GEAR    HALF / THIRD / QUARTER: what Skip drops to
  BEND    the toggle that switches all of it in (down = the stock pedal)
Moth-grey blue solder mask with crimson and bone print, a carrier pigeon with a letter in the copper, REV GC-162.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file
registers a two-column layout at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["mothblue"] = dict(sub=(30, 38, 54), pour=(78, 94, 124), hi=(98, 116, 148), hi2=(128, 146, 176), hatch=(120, 136, 164),
                            panel=(30, 36, 50), line=(240, 236, 232), dim=(214, 214, 222), edge=(16, 20, 30), bevel=(128, 144, 176))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "pigeon":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    cur = lambda a, b, c, e: [tuple(q) for q in bb.bezier(a, b, c, e, 30)]  # noqa: E731
    # body and tail
    poly(cur((34, 66), (36, 100), (78, 112), (104, 92)) + [(148, 108), (142, 92), (150, 86), (112, 74)] + cur((112, 74), (92, 52), (60, 50), (34, 66)))
    # head, beak
    oval(38, 52, 19, 18)
    poly([(21, 48), (0, 58), (22, 60)])
    oval(33, 47, 3.6, 3.6, 0)
    # the raised wing, feathered
    poly(cur((58, 66), (66, 20), (100, 0), (142, -4)) + [(126, 12), (138, 14), (118, 28), (130, 32), (108, 46), (116, 52), (96, 74)])
    for a, b in (((74, 56), (124, 8)), ((82, 64), (118, 30)), ((90, 70), (108, 48))):
        d.line([at(*a), at(*b)], fill=0, width=int(bb.P(1.8)))
    # a neck band
    d.arc([at(22, 40), at(62, 78)], 20, 110, fill=0, width=int(bb.P(2.2)))
    # the letter in its beak, sealed
    poly([(-22, 56), (8, 50), (14, 74), (-16, 80)])
    d.line([at(-22, 56), at(-3, 68), at(8, 50)], fill=0, width=int(bb.P(1.8)))
    oval(-3, 69, 4, 4, 0)
    oval(-3, 69, 2, 2)
    # legs on their way
    for dx in (0, 16):
        d.line([at(70 + dx, 102), at(78 + dx, 122)], fill=255, width=int(bb.P(2.4)))
        for tx in (-7, 1, 8):
            d.line([at(78 + dx, 122), at(78 + dx + tx, 130)], fill=255, width=int(bb.P(1.8)))
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
CHIP_L, CHIP_R, CLOCK = (500, 298), (780, 298), (640, 470)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, CHIP_L[0], CHIP_L[1], 8, 118, 40, ("BUCKETS L", "4096"), socket=True, print_size=14)
    bb.dip(d, CHIP_R[0], CHIP_R[1], 8, 118, 40, ("BUCKETS R", "4096"), socket=True, print_size=14)
    bb.crystal(d, CLOCK[0], CLOCK[1], "CLOCK", 96, 30)
    bb.ceramic(d, 462, 420, 13, "47p")                                              # Bleed
    bb.glass_diode(d, 462, 520, (206, 110, 44), (30, 30, 30))                       # Rust
    bb.trimpot(d, 806, 98, 28, 40)                                                  # Stuck: the bias
    bb.silk_text(d, (786, 91), "BIAS", 13, anchor="ra")
    bb.film_box(d, 852, 384, 50, 26, "K1")                                          # Flip: the relay
    bb.electrolytic(d, 470, 150, 24, "")                                            # Starve: the supply
    bb.silk_text(d, (500, 139), "470u", 13, anchor="la")                            # beside it, clear of the red wire
    bb.resistor(d, 520, 590, 112)
    for k in range(7):                                                              # the path of the sound
        x = 576 + k * 22
        bb.solder_joint(d, x, 214, 4.5)


SPEC = dict(
    mask="mothblue",
    title="SPELLZ",
    rev="REV GC-162",
    mascot=("pigeon", 585, 260, 0.82),
    seed=162,
    top=[
        dict(kind="knob", param="Skip", name="Skip", pad_dx=LPAD, to=(522, 112),
             path=[lpad(0), (364, lpad(0)[1]), (380, lpad(0)[1] - 16), (380, 128), (396, 112), (522, 112)]),
        dict(kind="knob", param="Starve", name="Starve", pad_dx=LPAD, to=(448, 160),
             path=[lpad(1), (364, lpad(1)[1]), (380, lpad(1)[1] - 16), (380, 176), (396, 160), (448, 160)]),
        dict(kind="knob", param="Bleed", name="Bleed", pad_dx=LPAD, to=(449, 420),
             path=[lpad(2), (366, lpad(2)[1]), (400, 420), (449, 420)]),
        dict(kind="knob", param="Rust", name="Rust", pad_dx=LPAD, to=(434, 520),
             path=[lpad(3), (366, lpad(3)[1]), (382, lpad(3)[1] - 16), (382, 536), (398, 520), (434, 520)]),
    ],
    bottom=[
        dict(kind="knob", param="Stuck", name="Stuck", pad_dx=RPAD, to=(806, 84),
             path=[rpad(0), (822, rpad(0)[1]), (806, rpad(0)[1] + 16), (806, 84)]),
        dict(kind="knob", param="Flip", name="Flip", pad_dx=RPAD, to=(880, 397),
             path=[rpad(1), (948, 381), (932, 397), (880, 397)]),
        dict(kind="seg", param="Gear", name="Gear", options=["Half", "Third", "Quarter"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(559, 298), (721, 298)],                                                  # chip to chip
        [(596, 470), (500, 470), (500, 322)],                                      # the clock to both
        [(684, 470), (780, 470), (780, 322)],
        [(500, 274), (500, 214), (576, 214)],
        [(708, 214), (780, 214), (780, 274)],
        [(590, 112), (640, 140), (640, 214)],
        [(806, 112), (806, 160), (780, 214)],
        [(475, 420), (500, 440)],
        [(490, 520), (620, 520), (640, 492)],
    ],
    vias=[(640, 214), (500, 440)],
    parts=parts,
    tape=[],
    wires=[((854, 408), (660, 520), (400, 420), (470, 150), (206, 40, 74))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[
        (398, 50, "clock skips", 19, -3),
        (578, 390, "battery sags", 18, -2),
        (392, 446, "it leaks", 18, -2),
        (424, 562, "scratchy!", 19, -3),
        (846, 52, "goes nowhere", 17, -3),
        (836, 428, "crossed over", 17, -3),
    ],
    arrows=[],
    skulls=[(560, 556, 11)],
    stars=[(560, 52), (930, 522)],
    tag=(744, 512),
    legend=(640, 562),
)

PRODUCT = "Spellz"
TABS = ["PEDAL", "SHIFT", "BENT"]
ACTIVE = 2
DEMO = {"Skip": (0.35, "35 %"), "Starve": (0.2, "20 %"), "Bleed": (0.15, "15 %"), "Rust": (0.0, "0 %"),
        "Stuck": (0.6, "60 %"), "Flip": (0.45, "45 %"), "Gear": (0, ""), "Bend": (1, "")}
