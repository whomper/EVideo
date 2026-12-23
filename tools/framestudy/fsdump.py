#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The study's ways written as files for FSBENCH.TTP (fsbench.c), which
unpacks them on the Atari and times it: one case and size, each way a
file in OUTDIR.

    python3 tools/framestudy/fsdump.py OUTDIR CASE FMT WxH [--secs 5]

A file: "FSB1", u16 w, h, group bytes, groups a row, frames, way; then
each frame: u32 length, the body (even). A body (TD, MK, TK, TM): s16 dy,
s16 dx (the frame's motion), u16 runs; each run: u16 skip (groups from
the last run's end, in row order), u16 count | kind << 13, then
  kind 0  the groups' bytes (TD, TK); by planes (MK, TM): a mask byte a
          group (the words that changed, the first plane the top bit),
          padded to even, then those words
  kind 1  one group, repeated count times
  kind 2  nothing: the groups 4 rows above
  kind 3  nothing: the old screen's at (dx groups, dy rows)
  kind 4  (VQ) a u16 a group: under 0x8000 the book's group of that
          number copied; 0x8000 | N the group's bytes follow, put on the
          screen and in the book as number N (studyq.py's vq at 8, a book
          of 4096)
DF: u32 the TD body's length, then the TD body deflated (raw); L4: the
same, LZ4's block.
"""
import argparse
import os
import struct
import sys
import zlib

import numpy as np
import lz4.block

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import study  # noqa: E402
import videnc  # noqa: E402

WAYS = {"TD": 0, "MK": 1, "TK": 2, "TM": 3, "DF": 4, "L4": 5, "VQ": 6, "TL": 7}


def segments(k, gb):
    """a run's kinds -> [kind, start, end], short special ones as literal"""
    segs, x = [], 0
    while x < len(k):
        s = x
        while x < len(k) and k[x] == k[s]:
            x += 1
        segs.append([int(k[s]), s, x])
    for sg in segs:
        if sg[0] and (sg[2] - sg[1]) * gb < 8:
            sg[0] = 0
    out = []
    for sg in segs:
        if out and out[-1][0] == sg[0] == 0:
            out[-1][2] = sg[2]
        else:
            out.append(sg)
    return out


def body(ch, kind, tgt, old, upr, gb, mv, bymask, merge):
    runs = []
    for y in range(ch.shape[0]):
        rs = study.runs_of(ch[y])
        if merge:
            m = []
            for r in rs:
                if m and (r[0] - m[-1][1]) * gb <= 4:
                    m[-1][1] = r[1]
                else:
                    m.append(r)
            rs = m
        for a, b in rs:
            for kk, s, e in segments(kind[y, a:b], gb):
                runs.append((y, a + s, a + e, kk))
    out = bytearray(struct.pack(">hhH", mv[0], mv[1], len(runs)))
    pos = 0
    for y, x0, x1, kk in runs:
        lin = y * upr + x0
        out += struct.pack(">HH", lin - pos, (x1 - x0) | kk << 13)
        pos = y * upr + x1
        if kk == 0:
            if bymask:
                masks, words = bytearray(), bytearray()
                for x in range(x0, x1):
                    new = tgt[y, x].reshape(-1, 2)
                    d = (new != old[y, x].reshape(-1, 2)).any(-1)
                    masks.append(int(np.packbits(d)[0]))
                    words += new[d].tobytes()
                if len(masks) & 1:
                    masks.append(0)
                out += masks + words
            else:
                out += tgt[y, x0:x1].tobytes()
        elif kk == 1:
            out += tgt[y, x0].tobytes()
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("outdir")
    ap.add_argument("case")
    ap.add_argument("fmt")
    ap.add_argument("size")
    ap.add_argument("--secs", type=float, default=5)
    ap.add_argument("--tile-thr", type=float, default=12.0, help="TL (8x8 tiles in a book, studytile.py): the change threshold")
    a = ap.parse_args()
    src, start = [(s, t) for c, s, t in study.CASES if c == a.case][0]
    w, h = map(int, a.size.split("x"))
    clip = videnc.frames(os.path.join(study.CLIPS, src), start, a.secs, 12.5, w, h)
    fmt, upr, gb = a.fmt, w // 16, study.GB[a.fmt]
    pal, lut = study.palette(clip, fmt)
    planar = fmt not in ("tc16",)
    bodies = {k: [] for k in WAYS}
    shown = np.zeros((h, upr, gb), np.uint8)
    shown_rgb = None
    for fr in clip:
        px = videnc.reduce(fr, fmt, pal, lut, "ordered")
        gr = videnc.to_groups(px, fmt)
        rgb = videnc.rgb_of(px, fmt, pal)
        if shown_rgb is None:
            ch = np.ones((h, upr), bool)
        elif fmt == "mono":
            ch = (gr != shown).any(-1)
        else:
            ch = study.group_err(rgb, shown_rgb, upr) > study.THRESH
        tgt = shown.copy()
        tgt[ch] = gr[ch]
        kind = np.zeros((h, upr), np.int8)
        left = np.zeros_like(tgt)
        left[:, 1:] = tgt[:, :-1]
        fill = (tgt == left).all(-1)
        fill[:, 0] = False
        up = np.zeros_like(tgt)
        up[4:] = tgt[:-4]
        up4 = (tgt == up).all(-1)
        up4[:4] = False
        best, bestn, mv = (0, 0), 0, np.zeros((h, upr), bool)
        if shown_rgb is not None and ch.any():
            for dy, dx in study.MOVES:
                m = (study.shifted(shown, dy, dx) == gr).all(-1) & ch
                if m.sum() > bestn:
                    best, bestn, mv = (dy, dx), int(m.sum()), m
        kind[ch & fill] = 1
        kind[ch & up4] = 2
        kind[mv] = 3
        zero = np.zeros_like(kind)
        td = body(ch, zero, tgt, shown, upr, gb, (0, 0), False, True)
        bodies["TD"].append(td)
        bodies["MK"].append(body(ch, zero, tgt, shown, upr, gb, (0, 0), planar, False))
        bodies["TK"].append(body(ch, kind, tgt, shown, upr, gb, best, False, False))
        bodies["TM"].append(body(ch, kind, tgt, shown, upr, gb, best, planar, False))
        co = zlib.compressobj(6, zlib.DEFLATED, -15)
        bodies["DF"].append(struct.pack(">L", len(td)) + co.compress(td) + co.flush())
        bodies["L4"].append(struct.pack(">L", len(td)) + lz4.block.compress(td, store_size=False))
        shown = tgt
        if shown_rgb is None:
            shown_rgb = rgb.copy()
        else:
            sel = np.repeat(ch, 16, axis=1)
            shown_rgb[sel] = rgb[sel]
    import studyq
    studyq.run(clip, fmt, "vq", 8.0, bodies["VQ"])
    tl_final = []
    if fmt in ("st4", "f8") and h % 8 == 0:
        import studytile
        studytile.run_tile(clip, fmt, a.tile_thr, bodies["TL"], tl_final)
        planes = 4 if fmt == "st4" else 8
        scr = tl_final[0].astype(np.uint16)
        words = np.zeros((h, upr, planes), np.uint32)
        for p in range(planes):
            bits = ((scr >> p) & 1).reshape(h, upr, 16)
            words[:, :, p] = (bits * (1 << np.arange(15, -1, -1))).sum(-1)
        tl_sum = int(words.sum()) & 0xffffffff
    else:
        bodies.pop("TL")
        tl_sum = None
    os.makedirs(a.outdir, exist_ok=True)
    if tl_sum is not None:
        with open(os.path.join(a.outdir, "TL.SUM"), "w") as f:
            f.write("%08x\n" % tl_sum)
    for k, v in WAYS.items():
        if k not in bodies:
            continue
        with open(os.path.join(a.outdir, "%s.FSB" % k), "wb") as f:
            f.write(b"FSB1" + struct.pack(">HHHHHH", w, h, gb, upr, len(clip), v))
            for b in bodies[k]:
                b = b + b"\0" * (len(b) & 1)
                f.write(struct.pack(">L", len(b)) + b)
        print(k, "%.1f KB/s" % (sum(len(b) + 8 for b in bodies[k]) / len(clip) * 12.5 / 1024))


if __name__ == "__main__":
    main()
