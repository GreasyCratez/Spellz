"""params.py - Spellz's parameters for the skin, read from build/params.json (the native build writes it; src/Spellz.cpp is
the master). Also the Q-Link columns. MIT, (c) 2026 GreasyCratez."""
import json
import os

PJSON = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "params.json")
with open(PJSON, encoding="utf-8") as _f:
    PARAMS = json.load(_f)["params"]
NAMES = [p["name"] for p in PARAMS]
CHOICES = {p["name"]: p["choices"] for p in PARAMS if p["kind"] == "choice"}
BOOLS = [p["name"] for p in PARAMS if p["kind"] == "bool"]
DEFAULTS = {p["name"]: p["default"] for p in PARAMS}
TEXTS = {p["name"]: (str(p["display"]) + (" " + p["label"] if p.get("label") else "")) for p in PARAMS}

# the Q-Link columns, top to bottom, per page. Trim, Skew and Low Cut are touch-only knobs in the page headers.
COLUMNS = [["Time", "Feedback", "Filter", "Mix"], ["Color", "Rate", "Depth", "Shape"], ["Chaos", "Arp", "Spread", "Sync"]]
SHIFT = [["Tap", "Engage", "Latch", "Hold Mode"], ["LFO Sync", "Trails", "Half Clock", "Mix Mode"],
         ["Mod Filter", "Mod Fdbk", "Mod Color", "Mod Mix"], ["Swell Time", "Swell To", "Duck", "Age"]]
BENT = [["Skip", "Starve", "Bleed", "Rust"], ["Stuck", "Flip", "Gear", "Bend"]]
