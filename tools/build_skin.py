#!/usr/bin/env python3
"""Spellz: draw and check the skin. Skin-only preview. Use build_all.py for a complete build.

    python tools/build_skin.py     params.json -> skins/ + docs/skin-preview/ -> map check -> UI preview -> logo check

The 3D page is baked separately (python tools/stomp3d/bake.py and bake.py --page=shift, needs Blender and shapely); tools/chassis/ holds the
result, so this needs only Pillow and numpy.
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
sys.path.insert(0, HERE)
import params as T  # noqa: E402

PJSON = os.path.join(PROJ, "build", "params.json")


def step(title, cmd):
    print("== " + title, flush=True)
    if subprocess.call(cmd, cwd=SDK) != 0:
        sys.exit("FAILED: " + title)


def check_map():
    """The Q-Links follow the tables, and every parameter has a control on a page."""
    print("== Q-Link order and reachable parameters", flush=True)
    load = lambda n: json.load(open(os.path.join(PROJ, "skins", n), encoding="utf-8"))  # noqa: E731
    maps = load("Q-Links.json")["Screen Mode Q-Links"]["map"]
    for m, cols in zip(maps, (T.COLUMNS, T.SHIFT, T.BENT)):
        got = [[m["Q-Links"]["Q-Link %d" % (13 + c - 4 * r)] for r in range(4)] for c in range(len(cols))]
        want = [[T.NAMES.index(p) for p in col] for col in cols]
        used = sum(v >= 0 for v in m["Q-Links"].values())
        if got != want or m["Bank Direction"] != "Column" or used != sum(map(len, cols)):
            sys.exit("FAILED: tab %s Q-Links are %s, the table says %s" % (m["Tab"], got, want))
    bound = set()
    for tab in load("TUI.json")["pageData"]["tabs"]:
        text = json.dumps(tab["componentDefinition"])
        bound |= {i for i in range(len(T.NAMES)) if '"Parameter %d"' % i in text}
    missing = [n for i, n in enumerate(T.NAMES) if i not in bound]
    if missing:
        sys.exit("FAILED: no control for " + ", ".join(missing))
    print("OK: %d parameters, all on a page; %d + %d + %d Q-Links in column order" % (len(T.NAMES), len(sum(T.COLUMNS, [])), len(sum(T.SHIFT, [])), len(sum(T.BENT, []))))


def stage():
    """preview_ui.py and the validator read a built plugin folder. This stage holds the skin only (no library): not installable."""
    out = os.path.join(PROJ, "build", "skin-stage")
    shutil.rmtree(out, ignore_errors=True)
    shutil.copytree(os.path.join(PROJ, "skins"), os.path.join(out, "Plugin Skins"))
    shutil.copy(os.path.join(PROJ, "plugin.json"), out)
    return out


def validate_skin(out):
    """The SDK validator's own skin and Knob FX checks (its library checks need a build)."""
    print("== SDK validator, skin part", flush=True)
    sys.path.insert(0, os.path.join(SDK, "tools"))
    import validate as V
    rep = V.Report()
    V.check_skins(rep, os.path.join(out, "Plugin Skins"), len(T.NAMES))
    V.check_knob_fx(rep, json.load(open(os.path.join(out, "plugin.json"), encoding="utf-8")), json.load(open(PJSON, encoding="utf-8")))
    print("validator: %d errors, %d warnings" % (rep.errors, rep.warnings))
    if rep.errors or rep.warnings:
        sys.exit("FAILED: SDK validator, skin part")


def main():
    py = sys.executable
    step("skin", [py, os.path.join(HERE, "make_skin.py"), PJSON, os.path.join(PROJ, "skins"), "--preview", os.path.join(PROJ, "docs", "skin-preview")])
    check_map()
    out = stage()
    step("UI preview", [py, os.path.join(SDK, "tools", "preview_ui.py"), out, "--params", PJSON])
    validate_skin(out)
    step("logo check", [py, os.path.join(SDK, "plugins", "GreasyCratez-Handbook", "tools", "logo_check.py"), PROJ])


if __name__ == "__main__":
    main()
