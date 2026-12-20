#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""evideo.prg under FreeMiNT and XaAES (common/tests/xaaes/run.py: make
base and fetch.py there first), where its dialogs are windows: Settings
opened over the main window and moved away by its title bar; the part of
the main window it uncovered must be drawn again at once, the same as
before Settings opened (guidelines 3.5: the window behind a dialog is
drawn while the dialog waits, not when it closes).

    python3 tests/hatari/xaaes.py WORK [--machine tt|falcon|ct60]  (ct60: a 68060, the overlays' row)

Exit 1 when the uncovered part differs, or a step didn't come.
"""
import argparse
import os
import re
import subprocess
import sys

from PIL import Image, ImageChops

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tools"))
import machines  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("--machine", default="tt", choices=["tt", "falcon", "ct60"])
ap.add_argument("--prg", default=os.path.join(ROOT, "binary", "evideo.prg"))
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":97"))
a = ap.parse_args()

work = os.path.abspath(a.work)
os.makedirs(work, exist_ok=True)
inf = os.path.join(work, "evideo.inf")
with open(inf, "w", newline="") as f:
    f.write("NATFEATS=1\r\n")
run = os.path.join(work, "run")
log = os.path.join(run, "hatari.log")
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def xa(steps):
    return subprocess.run([sys.executable, os.path.join(ROOT, "common", "tests", "xaaes", "run.py"), run,
                           machines.emutos(), a.prg, "--copy", inf, "--machine", a.machine,
                           "--display", a.display, "--steps", steps]).returncode


def rect(line):
    m = re.search(r"%s (-?\d+) (-?\d+) (\d+) (\d+)" % line, open(log, errors="replace").read())
    return tuple(int(v) for v in m.groups()) if m else None


# Settings is centred: where it opens is its line's, learnt by a first boot (its place moves with the
# machine's screen and the dialog's height: a drag from a place fixed for one of them took the tree, not
# the title, and moved nothing, 8 Dec 2026); its title bar is the 19 pixels above its tree (XaAES's
# window). Moved straight down by DY, as far as the screen lets it, it uncovers its top DY rows
SCREEN_H = {"tt": 960, "falcon": 480, "ct60": 480}[a.machine]
SCREEN_W = {"tt": 1280, "falcon": 640, "ct60": 640}[a.machine]
xa("until EVIDEO ready;ctrl ,;until EVIDEO settings;wait 3")
first = rect("EVIDEO settings")
tx, ty = (first[0] + first[2] // 2, first[1] - 10) if first else (SCREEN_W // 2, SCREEN_H // 2)
DY = min(240, SCREEN_H - (first[1] + first[3]) - 8) if first else 240
rc = xa("until EVIDEO ready;move %d %d;wait 3;shot;ctrl ,;until EVIDEO settings;wait 3;shot;"
        "drag %d %d %d %d;wait 8;shot" % (SCREEN_W - 10, SCREEN_H - 10, tx, ty, tx, ty + DY))
win, dlg = rect("EVIDEO work"), rect("EVIDEO settings")
check(rc == 0 and win and dlg, "EVideo started and Settings opened (%s, %s)" % (win, dlg))
shots = sorted(os.listdir(os.path.join(run, "shots"))) if os.path.isdir(os.path.join(run, "shots")) else []
check(len(shots) == 3, "three screenshots")
if not failed:
    before, after = (Image.open(os.path.join(run, "shots", s)).convert("L") for s in (shots[0], shots[2]))
    wx, wy, ww, wh = win
    dx, dy, dw, dh = dlg
    # the part of the main window's work area (EVideo's to draw; the frame is the AES's) that Settings
    # covered (its title bar and tree) and no longer does
    x0, x1 = max(wx, dx), min(wx + ww, dx + dw)
    # (less XaAES's frame above the moved window's title, 6 rows: on a 480-row screen it moves 111, and
    # its frame lay in the box's last rows, 8 Dec 2026)
    y0, y1 = max(wy, dy - 19), min(wy + wh, dy - 19 + DY - 6, dy + dh)
    check(x1 > x0 and y1 > y0, "Settings covered part of the main window (%d,%d to %d,%d)" % (x0, y0, x1, y1))
    if x1 > x0 and y1 > y0:
        box = (x0, y0, x1, y1)
        diff = ImageChops.difference(before.crop(box), after.crop(box))
        bad = sum(1 for p in diff.getdata() if p)
        check(bad == 0, "the uncovered part drawn again as before Settings opened (%d pixels differ)" % bad)

# a pick list, then Cancel and OK (EMail 2.48's crash, 20 Dec 2026: a dialog that built a pick list over
# the open window dialog's tree, which XaAES followed through its stale record: "PROCESS ... KILLED:
# MEMORY VIOLATION" on Cancel or OK). EVideo's pop-ups (popup.c) and alerts have trees of their own and
# none is built over Settings'; this opens Settings, opens Size's pop-up and picks, Cancel; again, a pick
# and OK; then once more, so that a process killed shows (no third Settings, the words in the log)
if first:
    sx, sy = first[0], first[1]
    pick = "click %d %d;wait 2;click %d %d;wait 2" % (sx + 314, sy + 26, sx + 314, sy + 26 + 34)
    rc = xa("until EVIDEO ready;ctrl ,;until EVIDEO settings;wait 3;%s;click %d %d;wait 3;"
            "ctrl ,;wait 4;%s;click %d %d;wait 3;ctrl ,;wait 4;shot" % (pick, sx + 303, sy + 216, pick, sx + 400, sy + 216))
    text = open(log, errors="replace").read()
    opened = len(re.findall(r"EVIDEO settings ", text))
    check(rc == 0 and opened >= 3, "Settings opened three times, with a pick list and Cancel or OK between (%d)" % opened)
    check("KILLED" not in text and "MEMORY VIOLATION" not in text and "Bombs" not in text,
          "no process killed (the log has no KILLED or MEMORY VIOLATION)")
print("xaaes on %s: %s" % (a.machine, "all passed" if not failed else "%d FAILED" % failed))
sys.exit(1 if failed else 0)
