#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The codebook's search on the Gateway, its input: each frame's changed
groups as studyq.py's vq at 8 finds them (12 floats a group: the four
cells' average colour), for vqsearch.c to time.

    python3 tools/framestudy/vqfeat.py OUT CASE FMT WxH [--secs 20]

OUT: u32 frames; each frame u32 groups, then the groups' 12 floats.
"""
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import study  # noqa: E402
import studyq  # noqa: E402
import videnc  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("out")
ap.add_argument("case")
ap.add_argument("fmt")
ap.add_argument("size")
ap.add_argument("--secs", type=float, default=20)
a = ap.parse_args()
src, start = [(s, t) for c, s, t in study.CASES if c == a.case][0]
w, h = map(int, a.size.split("x"))
clip = videnc.frames(os.path.join(study.CLIPS, src), start, a.secs, 12.5, w, h)
feats = []
studyq.run(clip, a.fmt, "vq", 8.0, None, feats)
with open(a.out, "wb") as f:
    f.write(struct.pack("<L", len(feats)))
    for ft in feats:
        f.write(struct.pack("<L", len(ft)) + ft.astype("<f4").tobytes())
print(a.out, len(feats), "frames,", sum(len(x) for x in feats), "groups")
