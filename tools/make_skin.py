#!/usr/bin/env python3
"""Spellz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal (seven knobs, two footswitches, four mode keys) and its deck: the repeats as stars, Trim and three
          Q-Link columns of four.
  SHIFT   the second functions on a wide panel: switches, the mod matrix, swell and care; four Q-Link columns.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--page shift]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_filmstrip_data, knob_overlay_data, overlay_component)  # noqa: E402
import art         # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
CHASSIS2 = os.path.join(HERE, "chassis_shift")
CH = None
FONT_SEMI = F.SEMI
VALUE_COL = (236, 240, 248)
SS = 4

PARAMS = T.NAMES
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES, BOOLS, COLUMNS = T.CHOICES, T.BOOLS, T.COLUMNS

DEMO, DEMO_TEXT = T.DEFAULTS, dict(T.TEXTS, Time="1/8.")
DEMO2 = {"Feedback": .84, "Mix": .66, "Color": .82, "Filter": .24, "Depth": .6, "Shape": .5, "Chaos": .7, "Arp": .4, "Spread": .9, "Hold Mode": 1, "LFO Sync": 1,
         "Trails": 1, "Half Clock": 1, "Latch": 1, "Mod Filter": .82, "Mod Fdbk": .34, "Duck": .5, "Age": .4, "Engage": 1, "Bend": 1}
DEMO2_TEXT = {"Feedback": "Endless 84", "Mix": "66 %", "Color": "82 %", "Filter": "LP 52", "Depth": "60 %", "Shape": "Square", "Chaos": "70 %", "Arp": "Oct+5ths", "Spread": "Ping 80",
              "Mod Filter": "+64 %", "Mod Fdbk": "-32 %", "Duck": "50 %", "Age": "40 %"}
REPEAT_FRAMES = 48


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


def fb_gain(k):
    if k < .7:
        return .90 * (k / .7) ** 1.2
    if k < .86:
        return .90 + .13 * (k - .7) / .16
    return 1.03 + .32 * (k - .86) / .14


def repeats_strip():
    """The repeats as stars along a flight path: how many, and how fast they fade, is Feedback."""
    x, y, w, h = F.DIAL
    a, b = CH.at(x + 8, y + 26), CH.at(x + w - 8, y + h - 4)
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    bw, bh = box[2:]
    strip = Image.new("RGBA", (bw, bh * REPEAT_FRAMES), (236, 238, 242, 0))
    for f in range(REPEAT_FRAMES):
        g = fb_gain(f / (REPEAT_FRAMES - 1))
        im = Image.new("RGBA", (bw * SS, bh * SS), (236, 238, 242, 0))
        d = ImageDraw.Draw(im)
        for i in range(12):
            u = 16 + i * (bw - 32) / 11.0
            v = bh / 2 + 9 * math.sin(i * .9)
            level = 1.0 if i == 0 else min(1.25, g ** i)
            alive = level > .07
            col = (232, 92, 124) if i == 0 else (236, 238, 242) if level <= 1 else (255, 120, 90)
            r = (6 + 9 * min(1.2, level)) if alive else 2.2
            al = int(70 + 185 * min(1.0, level)) if alive else 70
            if alive:
                art.star(d, u * SS, v * SS, r * SS, 11 + i, int(1.7 * SS), col + (al,))
            else:
                d.ellipse([(u - r) * SS, (v - r) * SS, (u + r) * SS, (v + r) * SS], fill=(150, 162, 190, al))
        strip.paste(im.resize((bw, bh), Image.LANCZOS), (0, f * bh))
    return strip, box


# ------------------------------------------------------------------------------------------------------------------
# Layout table (FLAT page positions; tools/face3d.py builds the 3D scene from it)
# ------------------------------------------------------------------------------------------------------------------
def pill(size, pill_w, pill_h=34, text=None, track=.4):
    """A printed choice; the chosen one sits in a cream pill (the touch area round it stays finger size)."""
    def draw(w, on):
        ink = F.PILL_INK if on else F.BONE
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), (F.PILL if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=F.PILL + (255,))
        f = ImageFont.truetype(FONT_SEMI, int(size * SS))
        x = cx - stomp3d.text_width(FONT_SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


def key(wg, p, x, y, off, on, wid=None, **more):
    wg.append(dict(kind="button", param=p, cx=x, cy=y, w=132, h=48, sizes=[21], text=off, text_on=on, lit=(150, 168, 214), ink=F.BONE, ink_on=F.PILL_INK,
                   off="key_%s_off.png" % p.lower().replace(" ", "_"), on="key_%s_on.png" % p.lower().replace(" ", "_"), pad=10, pad_y=10, pure=1.0, glow=.5, **more))
    if wid:
        wg[-1]["id"] = wid


def words(wg, p, x, y, names, size, cell):
    left = x - cell * len(names) / 2
    for i, t in enumerate(names):
        wg.append(dict(kind="legend", param=p, idx=i, n=len(names), x=left + i * cell, y=y - 25, w=int(cell), h=50, text=t, size=size, track=.4,
                       draw_img=pill(size, int(cell) - 6, text=t), img="%s_%d" % (p.lower().replace(" ", "_"), i)))
    wg[-1].update(label=p.upper(), label_at=(x, y - 40))


def knob(wg, p, x, y, style="deck", wid=None):
    vx = 40 if style == "shift" else F.VX                        # the wide panel's boxes hold "Runaway 92"
    wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + vx, wy=y + 15, size=F.DECK_KNOB, style=style, ww=112 if style == "shift" else F.WIN_W, wh=F.WIN_H,
                   label=p.upper(), label_at=(x + vx, y - 19)))
    if wid:
        wg[-1]["id"] = wid


def face_widgets():
    wg = []
    for name, x in F.TOP:
        wg.append(dict(kind="knob", id="face " + name, param=name, cx=x, cy=F.TOP_Y, wy=None, size=F.D_TOP, style="case"))
    for name, x, y in F.BIG:
        wg.append(dict(kind="knob", id="face " + name, param=name, cx=x, cy=y, wy=None, size=F.D_BIG, style="big"))
    for name, x, y in F.LOW:
        wg.append(dict(kind="knob", id="face " + name, param=name, cx=x, cy=y, wy=None, size=F.D_LOW, style="case"))
    at = F.LEDS["tap"]
    wg.append(dict(kind="led", param="Tap", id="lamp Tap", cx=at[0], cy=at[1], r=9.5, strip="led_tap.png", frames=2, glow_box=50, colors=[(255, 74, 92)], off=(122, 124, 136)))
    at = F.LEDS["on"]
    wg.append(dict(kind="led", param="Engage", id="lamp Engage", cx=at[0], cy=at[1], r=9.5, strip="led_engage.png", frames=2, order=(0, 1), glow_box=50,
                   colors=[(255, 60, 140), (40, 160, 255)], off=(122, 124, 136)))
    wg.append(dict(kind="ledover", param="Trails", also="Engage", base="lamp Engage", frame=2, img="led_trails.png", cx=at[0], cy=at[1]))
    for p, x, shown in (("Tap", F.FOOT_X[0], "Tap"), ("Engage", F.FOOT_X[1], "Engage")):
        wg.append(dict(kind="stomp", id="stomp " + shown, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))
    for (p, x), lit in zip(F.BUTTONS, ((255, 74, 100), (90, 180, 255), (60, 170, 255), (255, 170, 70))):
        wg.append(dict(kind="button", param=p, id="face " + p, cx=x, cy=F.BUTTON_Y, size=F.BUTTON_D, text="", sizes=[10], lit=lit, color=(132, 138, 150), ink=F.INK, ink_on=F.INK,
                       draw=lambda d, cx, cy, s, on: None, off="mode_%s_off.png" % p.split()[0].lower(), on="mode_%s_on.png" % p.split()[0].lower(), pad=24, pad_y=24, glow=.7, pure=1.4))
    for c, col in enumerate(COLUMNS):
        for r, p in enumerate(col):
            x, y = F.COLS[c], F.ROWS[r]
            if p == "Sync":
                words(wg, p, x, y + 13, ("FREE", "TAP", "MPC"), 20, 51)
            else:
                knob(wg, p, x, y)
    knob(wg, "Trim", F.COLS[2], 82)
    return wg


def shift_widgets():
    wg = []
    labels = {"Tap": ("TAP / HOLD", "HELD"), "Engage": ("OFF", "ON"), "Latch": ("LATCH OFF", "LATCHED"), "LFO Sync": ("FREE", "TO DELAY"),
              "Trails": ("STANDARD", "TRAILS"), "Half Clock": ("FULL CLOCK", "HALF CLOCK")}
    names = {"Tap": "TAP SWITCH", "Engage": "ENGAGE", "Latch": "SWELL LATCH", "LFO Sync": "LFO SYNC", "Trails": "BYPASS", "Half Clock": "CLOCK"}
    for c, col in enumerate(T.SHIFT):
        for r, p in enumerate(col):
            x, y = F.SCOLS[c], F.ROWS[r]
            if p == "Hold Mode":
                words(wg, p, x, y + 13, ("SWELL", "HOLD"), 21, 86)
            elif p == "Mix Mode":
                words(wg, p, x, y + 13, ("PAN", "NORM"), 21, 86)
            elif p in labels:
                key(wg, p, x, y + 13, *labels[p], wid="shift " + p)
                wg[-1].update(label=names[p], label_at=(x, y - 24))
            else:
                knob(wg, p, x, y, "shift")
    knob(wg, "Skew", F.SCOLS[2] + 40, 74, "shift")
    knob(wg, "Low Cut", F.SCOLS[3] + 24, 74, "shift")
    return wg


def extra_widgets():
    film, box = repeats_strip()
    return [dict(kind="film", name="repeats", param="Feedback", box=box, strip="repeats.png", frames=REPEAT_FRAMES, film=film)]


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
R = "%d %d %d %d"
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))




def is_face(w):
    return str(w.get("id", "")).startswith(("face", "stomp", "lamp")) or w["kind"] == "ledover"


def frames_of(ws, cols, ch):
    parts = [w for w in ws if not is_face(w)]
    return [skin.qrect(parts, c, pad=0, ch=ch, side=0) for c in cols]


def shift_frames(ws, cols, ch, room=13):
    """The SHIFT page's Q-Link frames: round every control and printed word of a column, with room to spare."""
    out = []
    for x, col in zip(F.SCOLS, cols):
        boxes = []
        for w in ws:
            if w["param"] in col:
                bx, by, bw, bh = w.get("cell") or w.get("box") or (w["x"], w["y"], w["w"], w["h"])
                boxes.append((bx, by, bx + bw, by + bh))
        boxes += [t for t in ch.a["texts"] if abs((t[0] + t[2]) / 2 - x) < 150 and t[1] > F.HEAD_Y + 20]
        x0, y0 = int(min(b[0] for b in boxes)) - room, int(min(b[1] for b in boxes)) - room
        x1, y1 = int(math.ceil(max(b[2] for b in boxes))) + room, int(math.ceil(max(b[3] for b in boxes))) + room
        out.append("%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0))
    return out


def no_repeats(definitions, names):
    """A component name used twice (also on another page) shows stray values on the MPC: stop."""
    for what, got in (("component definition", definitions), ("control", names)):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))


def hold_pad(w):
    """The Tap switch. On a real MPC a Button with ResetOnGestureEnd lets go at once (0.1.1: taps work, a hold does not), and a
    sprung Slider only wakes up when the finger slides (Jitterz 0.1.2, Live III). An XYPad takes the value where the finger
    lands. 0 means let go, so the pad is EDGE px larger than the key and its zero end is not under the finger."""
    EDGE = 8
    x, y, bw, bh = w["box"]
    pics = []
    if w["kind"] != "stomp":
        img = lambda n: obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", n))  # noqa: E731
        pics = [entry(skin.ident(w) + " up", "Image", img(w["off"]), R % (x, y, bw, bh), "No", "Show", "Always")]
        pics += [entry(skin.ident(w) + word, "Image", img(w["on"]), R % (x, y, bw, bh), "No", "Show", "Always", invalidating=["NonZero/" + H(p)]) for p, word in (("Touch", " touched"), ("Tap", " down"))]
    data = obj(("version", 1), ("xPositionHandle", "ResetOnGestureEnd/" + H("Touch X")), ("yPositionHandle", "ResetOnGestureEnd/" + H("Touch")), ("image", "clear.png"))
    return pics + [entry(skin.ident(w), "XYPad", data, R % (x - EDGE, y - EDGE, bw + 2 * EDGE, bh + 2 * EDGE), "No", "Show", "Always")]


def page_children(ws, extra):
    children = []
    for w in extra:
        children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "ledover": 0.5, "knob": 1, "legend": 2, "button": 3, "stomp": 4}
    for w in sorted(ws, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["param"] == "Tap" and w["kind"] in ("stomp", "button"):      # on while the finger is there
            children += hold_pad(w)
            continue
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w["param"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
            if w["param"] == "Tap" and w["kind"] == "led":                # lit by the finger too
                lit = obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "led_tap_lit.png"))
                children.append(entry("tap lamp lit", "Image", lit, R % tuple(w["box"]), "No", "Show", "Always", invalidating=["NonZero/" + H("Touch")]))
    return children


def build_tui(face, shift, extra, cell_defs, rects, rects2):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    children = page_children(face, extra)
    second = page_children(shift, [])
    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], children, BGC, bg_image="bg_pedal.png")), ("qlinkBoundsData", rects)),
            obj(("version", 1), ("tabName", "SHIFT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], second, BGC, bg_image="bg_shift.png")), ("qlinkBoundsData", rects2))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 2), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff120f0c", bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    no_repeats([k for k, _ in defs], [dict(dict(c)["componentData"])["name"] for c in children + second + bchildren])
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(cols)))
               for i, cols in enumerate((COLUMNS, T.SHIFT, bent_spec.qlink_columns(bent_spec.SPEC)))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS)))


# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, ws, extra, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    for w in extra:
        im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    for w in ws:
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            skin.preview(im, w, assets, norm, text.get(w["param"], ""), font(21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        names = [p["name"] for p in json.load(f)["params"]]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters are %s, the skin expects %s" % (names, PARAMS))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--page", default="")
    a = ap.parse_args()
    check_params(a.params)
    if a.scene:
        # the bake's legibility gate reads the choices as words (width, size, neighbours), not as pictures
        ws = shift_widgets() if a.page == "shift" else face_widgets()
        F.build([{k: v for k, v in w.items() if k != "draw_img"} for w in ws], a.page or "pedal").export(a.scene)
        return
    global CH
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(246, 248, 252), edge=(2, 2, 6, 120))
    pointers = {"big": dict(line, width=5.6), "case": dict(line, width=4.8), "deck": dict(line, width=4.2), "shift": dict(line, width=4.2)}
    pages = []
    for chassis, widgets, bgname in ((CHASSIS, face_widgets(), "bg_pedal.png"), (CHASSIS2, shift_widgets(), "bg_shift.png")):
        CH = stomp3d.Chassis(chassis)
        ws = skin.place(CH, widgets)
        ex = extra_widgets() if bgname == "bg_pedal.png" else []
        skin.save_parts(CH, ws, save, pointers, FONT_SEMI)
        for w in ex:
            save(w["strip"], w["film"])
        if "led_tap.png" in assets and "led_tap_lit.png" not in assets:
            save("led_tap_lit.png", stomp3d.frame(assets["led_tap.png"], 1, 2))
        bg = CH.background()
        bg.convert("RGB").save(os.path.join(a.out, bgname), optimize=True)
        cols = COLUMNS if bgname == "bg_pedal.png" else T.SHIFT
        pages.append((ws, ex, bg, frames_of(ws, cols, CH) if bgname == "bg_pedal.png" else shift_frames(ws, cols, CH)))
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    (face, extra, bg, rects), (shift, _, bg2, rects2) = pages
    cells = dict(skin.defs(face, VALUE_COL, height=25.0))
    cells.update(skin.defs(shift, VALUE_COL, height=25.0))
    for name, data in (("TUI.json", build_tui(face, shift, extra, cells, rects, rects2)), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        bent = lambda: bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)  # noqa: E731
        for name, im in (("PEDAL (clean)", render_preview(bg, face, extra, assets)), ("PEDAL (Q-Links)", render_preview(bg, face, extra, assets, rects)),
                         ("PEDAL (played)", render_preview(bg, face, extra, assets, (), DEMO2, DEMO2_TEXT)),
                         ("SHIFT", render_preview(bg2, shift, [], assets)), ("SHIFT (Q-Links)", render_preview(bg2, shift, [], assets, rects2, DEMO2, DEMO2_TEXT)), ("BENT", bent())):
            im.convert("RGB").save(os.path.join(a.preview, "Spellz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
