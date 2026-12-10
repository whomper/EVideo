#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The showcase picture (the guidelines' 1.5, decided 10 Dec 2026): EVideo
playing a film of the corpus (docs/CORPUS.md: Big Buck Bunny, CC BY 3.0,
the Blender Foundation; tools/clips.sh fetches it) through the real video
service, 480x300 in 256 colours, on the reference configuration
(Falcon-4:256, TOS 4.04, NVDI), paused on its first picture (sent whole), the pointer
out of the way; saved as a palette PNG.

    make && sh tools/clips.sh && python3 tests/hatari/shots.py WORK [OUT.png]
"""
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.append(HERE)
import speed  # noqa: E402
import card  # noqa: E402

work = os.path.abspath(sys.argv[1])
out = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.path.join(ROOT, "docs", "evideo.png")
film = os.path.join(ROOT, "build", "clips", "bbb480.webm")
if not os.path.exists(film):
    sys.exit("shots: no %s (sh tools/clips.sh)" % film)
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
gate, page, srv = card.gateway(work, 40, src=film, start=118, title="Big Buck Bunny")
r = speed.Rig(os.path.join(work, "atari"), "Falcon-4:256", nvdi=True, display=os.environ.get("RIG_DISPLAY", ":93"))
r.extra += r.m.network(400000)
shutil.copy(os.path.join(ROOT, "binary", "evideo.prg"), os.path.join(work, "evideo.prg"))
r.put(os.path.join(work, "evideo.prg"))
# (SIZE=5: 480x300 in the INF's numbers; FPS=3: 12.5; no sound: a picture)
r.write("evideo.inf", "NATFEATS=1\n\nGATE=127.0.0.1\n\nGATEPORT=%d\n\nADDRESS=%s\n\nSIZE=5\n\nFPS=3\n\nSOUND=0\n\n"
        "WINDOW=64,28\n" % (gate.port, page))
try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=400)
    r.key("space")
    end = time.time() + 120
    while time.time() < end and "EVIDEO status: Playing" not in r.console():
        time.sleep(1)
    time.sleep(2)
    r.key("space")                      # paused on the first picture, sent whole; the strip's Play
    time.sleep(3)
    # (the pointer to the screen's corner, off the window: xdotool's place is the X screen's,
    # Hatari's window's corner added, as speed.py's click)
    g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
    r.xdo("mousemove", str(int(g["X"]) + 638), str(int(g["Y"]) + 478))
    time.sleep(2)
    shot = r.shot("showcase")
finally:
    r.stop()
    gate.stop()
    srv.shutdown()
from PIL import Image  # noqa: E402
im = Image.open(shot).convert("RGB")
n = len(im.getcolors(1 << 16) or [])
im.convert("P", palette=Image.ADAPTIVE, colors=256).save(out, optimize=True)
print("shots: %s, %dx%d, %d colours" % (out, im.width, im.height, n))
