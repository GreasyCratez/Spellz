#!/usr/bin/env python3
"""Compile and run the tests with the SDK's own compiler, side by side.   python tools/run_tests.py"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
venv = os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts" if os.name == "nt" else "bin", "python" + (".exe" if os.name == "nt" else "3"))


def one(name):
    exe = os.path.join(PROJ, "build", name + ".exe")
    r = subprocess.run([venv, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-DGC_MEMORY_CHECK", "-I" + os.path.join(SDK, "framework"), "-I" + os.path.join(PROJ, "src"), os.path.join(PROJ, "tests", name + ".cpp"), "-o", exe], capture_output=True, text=True)
    if r.returncode == 0:
        r = subprocess.run([exe], capture_output=True, text=True)
    return "== %s\n%s%s" % (name, r.stdout, r.stderr if r.returncode else ""), r.returncode


os.makedirs(os.path.join(PROJ, "build"), exist_ok=True)
with ThreadPoolExecutor(2) as ex:
    got = list(ex.map(one, ("engine_test", "click_test", "panel_test")))
print("\n".join(t for t, _ in got))
sys.exit(any(c for _, c in got))
