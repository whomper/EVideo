#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The frame-coding study's fourth part (decided 23 Dec 2026): the palette.
aeravid chooses a stream's palette once, by a median cut of the first
frame it is given (and videogate gives it none but for black and white), so
a scene that looks nothing like that frame is drawn in the wrong colours;
the STV format sends a new palette at each scene. Each way's picture error
against the film (studyq's: the mean difference of 4 x 4 pixels' average
colour, 0-255 a gun), every frame drawn whole (the palette alone, no
threshold), over a stretch of a film with its cuts:

  first    today's: the palette of the stream's first frame
  global   one palette for the whole stretch (a montage of 16 frames, as
           study.py's: a file's two passes, not a live stream's)
  scene6   a palette for each scene, from its first 6 frames (what a
           Gateway with its 2 s of lead could do live), put in at the cut
  scene    a palette for each scene, from the whole scene (the best)
  lead     what a Gateway with its 2 s of lead can do: every 2 s (25 frames) a palette from that window
           (12 of its frames) and the current one's error over it; the new one is put in, whole picture
           sent again, where it is 25% nearer the film (a cut or a slow change of the picture's colours)

A cut: the mean difference of 32 x 18 greys between two frames over CUT.
A palette change costs its registers (st4: 32 bytes, f8: 239 x 3) and the
whole picture sent again at the cut; "extra" is what that is over the
groups that would have changed anyway at the threshold 8.

    python3 tools/framestudy/studypal.py [--secs 60] [--only CASE] [--json OUT]
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import study  # noqa: E402
import studyq  # noqa: E402
import videnc  # noqa: E402

CUT = 22.0
MINSCENE = 12
CASES = [("opening", "bbb480.webm", 0), ("typical", "bbb480.webm", 120), ("heavy", "bbb480.webm", 360)]
FORMATS = [("st4", 240, 136), ("f8", 240, 136)]


def thumbs(clip):
    g = clip.astype(np.float32).mean(-1)
    h, w = g.shape[1:]
    return g[:, :h // 18 * 18, :w // 32 * 32].reshape(len(clip), 18, h // 18, 32, w // 32).mean((2, 4))


def scenes(clip):
    t = thumbs(clip)
    d = np.abs(np.diff(t, axis=0)).mean((1, 2))
    cuts, last = [0], 0
    for i, v in enumerate(d, 1):
        if v > CUT and i - last >= MINSCENE:
            cuts.append(i)
            last = i
    return cuts + [len(clip)]


def pal_of(frames, fmt):
    n = {"st4": 16, "f8": 239}[fmt]
    p = videnc.make_palette(frames, n, 4 if fmt == "st4" else 6)
    return p, videnc.nearest_lut(p)


def err_of(fr, fmt, pal, lut):
    px = videnc.reduce(fr, fmt, pal, lut, "ordered")
    return float(np.abs(studyq.box4(pal[px]) - studyq.box4(fr)).mean())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--secs", type=float, default=60)
    ap.add_argument("--only")
    ap.add_argument("--json")
    a = ap.parse_args()
    res = {}
    for case, src, start in CASES:
        if a.only and case != a.only:
            continue
        for fmt, w, h in FORMATS:
            clip = videnc.frames(os.path.join(study.CLIPS, src), start, a.secs, 12.5, w, h)
            cuts = scenes(clip)
            first = pal_of(clip[:1], fmt)
            glob = pal_of(clip, fmt)
            errs = {k: [] for k in ("first", "global", "scene6", "scene", "lead")}
            # (lead: rolling windows of 25 frames)
            cur = pal_of(clip[:25:2], fmt)
            changes = 0
            for a0 in range(0, len(clip), 25):
                win = clip[a0:a0 + 25]
                cand = pal_of(win[::2], fmt)
                e_cur = np.mean([err_of(f, fmt, *cur) for f in win[::3]])
                e_new = np.mean([err_of(f, fmt, *cand) for f in win[::3]])
                if a0 == 0 or e_new < 0.75 * e_cur:
                    cur = cand
                    changes += a0 > 0
                errs["lead"].extend(err_of(f, fmt, *cur) for f in win)
            for s in range(len(cuts) - 1):
                a0, b0 = cuts[s], cuts[s + 1]
                p6 = pal_of(clip[a0:min(b0, a0 + 6)], fmt)
                pw = pal_of(clip[a0:b0], fmt)
                for i in range(a0, b0):
                    errs["first"].append(err_of(clip[i], fmt, *first))
                    errs["global"].append(err_of(clip[i], fmt, *glob))
                    errs["scene6"].append(err_of(clip[i], fmt, *p6))
                    errs["scene"].append(err_of(clip[i], fmt, *pw))
            gb = study.GB[fmt]
            full = (w // 16) * h * gb
            # (the groups a cut would change anyway at today's threshold, on the global palette)
            ch = []
            for c in cuts[1:-1]:
                x0, x1 = clip[c - 1], clip[c]
                r0 = glob[0][videnc.reduce(x0, fmt, glob[0], glob[1], "ordered")]
                r1 = glob[0][videnc.reduce(x1, fmt, glob[0], glob[1], "ordered")]
                ch.append(float((study.group_err(r1, r0, w // 16) > study.THRESH).mean()))
            regs = 32 if fmt == "st4" else 239 * 3
            r = {"scenes": len(cuts) - 1, "frames": len(clip), "lead_changes": int(changes)}
            for k, v in errs.items():
                r[k] = {"err": float(np.mean(v)), "p95": float(np.percentile(v, 95)), "worst10pct": float(np.mean(sorted(v)[-len(v) // 10:]))}
            r["cut_extra_bytes"] = int(full * (1 - np.mean(ch)) + regs) if ch else 0
            r["cut_full_bytes"] = full
            res["%s %s %dx%d" % (case, fmt, w, h)] = r
            print("%s %s %dx%d" % (case, fmt, w, h), json.dumps(r, sort_keys=True, default=lambda v: round(v, 2)), flush=True)
    if a.json:
        with open(a.json, "w") as f:
            json.dump(res, f, indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
