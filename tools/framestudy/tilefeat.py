#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The tiles' search on the Gateway, its input (as vqfeat.py's for groups):
each frame's changed 8x8 tiles as studytile.py's tile@T finds them (12
floats a tile: the four 4x4 cells' average colour), for vqsearch.c to time
(cc -O2 -DK=2048 -o vqsearch vqsearch.c).

    python3 tools/framestudy/tilefeat.py OUT CASE FMT WxH [--secs 20] [--thr 12]

OUT: u32 frames; each frame u32 tiles, then the tiles' 12 floats.
"""
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import study  # noqa: E402
import studytile  # noqa: E402
import videnc  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("out")
ap.add_argument("case")
ap.add_argument("fmt")
ap.add_argument("size")
ap.add_argument("--secs", type=float, default=20)
ap.add_argument("--thr", type=float, default=12.0)
a = ap.parse_args()
src, start = [(s, t) for c, s, t in study.CASES if c == a.case][0]
w, h = map(int, a.size.split("x"))
clip = videnc.frames(os.path.join(study.CLIPS, src), start, a.secs, 12.5, w, h)
feats = []
studytile.run_tile(clip, a.fmt, a.thr, None, None, feats)
with open(a.out, "wb") as f:
    f.write(struct.pack("<L", len(feats)))
    for ft in feats:
        f.write(struct.pack("<L", len(ft)) + ft.astype("<f4").tobytes())
print(a.out, len(feats), "frames,", sum(len(x) for x in feats), "tiles")
