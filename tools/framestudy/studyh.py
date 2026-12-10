#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The frame-coding study: where the changed groups are, said three ways,
the groups' bytes the same (today's screen exactly):

  heads   today's: a run's u16 skip and u16 count (with the merge of a
          gap of 4 bytes or less)
  bitmap  a bit a group of the window, then the changed groups' bytes
  rows    a byte a row (its runs), and a run's byte skip and byte count
          (a window up to 255 groups wide: 4080 pixels)

    python3 tools/framestudy/studyh.py [--secs 20]
"""
import argparse
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import study  # noqa: E402
import videnc  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--secs", type=float, default=20)
    a = ap.parse_args()
    for case, src, start in study.CASES:
        for fmt, w, h in study.SIZES:
            clip = videnc.frames(os.path.join(study.CLIPS, src), start, a.secs, 12.5, w, h)
            upr, gb = w // 16, study.GB[fmt]
            pal, lut = study.palette(clip, fmt)
            shown = np.zeros((h, upr, gb), np.uint8)
            shown_rgb = None
            tot = {"heads": 0, "bitmap": 0, "rows": 0}
            for fr in clip:
                px = videnc.reduce(fr, fmt, pal, lut, "ordered")
                gr = videnc.to_groups(px, fmt)
                rgb = videnc.rgb_of(px, fmt, pal)
                if shown_rgb is None:
                    ch = np.ones((h, upr), bool)
                    shown_rgb = rgb.copy()
                elif fmt == "mono":
                    ch = (gr != shown).any(-1)
                else:
                    ch = study.group_err(rgb, shown_rgb, upr) > study.THRESH
                    sel = np.repeat(ch, 16, axis=1)
                    shown_rgb[sel] = rgb[sel]
                shown[ch] = gr[ch]
                nch = int(ch.sum())
                tot["heads"] += study.HEAD + study.body_today(ch, gb)
                tot["bitmap"] += study.HEAD + (h * upr + 7) // 8 + nch * gb
                runs = sum(len(study.runs_of(ch[y])) for y in range(h))
                tot["rows"] += study.HEAD + h + 2 * runs + nch * gb
            print("%-8s %-5s %dx%d  " % (case, fmt, w, h) + "  ".join(
                "%s %6.1f KB/s" % (k, v / len(clip) * 12.5 / 1024) for k, v in tot.items()), flush=True)


if __name__ == "__main__":
    main()
