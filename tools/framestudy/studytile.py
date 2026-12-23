#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The frame-coding study's third part (decided 23 Dec 2026): the idea
taken from the STV format (STVQVIEW, 23 Dec 2026), 8x8 tiles in a codebook
that both ends keep, against studyq.py's codebook of 16x1 groups.

  tile@T   the picture as 8x8 tiles (the dither's period, 4, divides the
           tile, so a tile put anywhere keeps its dither's phase): a tile
           changed by more than T (its four 4x4 cells' average colour,
           studyq's measure) is sent as a u16 number of a tile in the book
           within T of it, else whole, joining the book (K = 2048, the
           oldest replaced first, as STV's). The frame's tiles are a
           u32 mask each column of 32 rows (a set bit: unchanged), then a
           u16 a changed tile, so an unchanged frame is 4 bytes a column.
  vq@T     studyq's groups, for the same clip, size and T

For each: KB/s at 12.5 frames a second and the error against the film
(studyq's: the mean difference of 4 x 4 pixels' average colour, over every
frame), so a column compares at one error. Sizes have heights of a
multiple of 8 (STV's tiles), the study's 240x135 and 320x180 as 240x136
and 320x184.

    python3 tools/framestudy/studytile.py [--secs 20] [--only CASE] [--sizes st4-240x136,...] [--json OUT]
"""
import argparse
import json
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import study  # noqa: E402
import studyq  # noqa: E402
import videnc  # noqa: E402

K = 2048
SIZES = [("st4", 240, 136), ("f8", 240, 136), ("f8", 320, 184)]
TILE = {"st4": 32, "f6": 48, "f8": 64}      # a tile's bytes: its planes' bytes, 8 rows


def box4(a):
    return studyq.box4(a)


def tile_bytes(t, planes):
    """an 8x8 tile of pens as the screen holds it: each row's plane bytes, plane 0 first (8 x planes bytes)"""
    out = bytearray()
    for r in range(8):
        for p in range(planes):
            out.append(int(np.packbits((t[r] >> p) & 1)[0]))
    return bytes(out)


def run_tile(clip, fmt, thr, bodies=None, final=None, feats=None):
    """bodies: each frame's STV-like body is put in it (fsdump.py's TL): a u16 count of new tiles, each a u16
    book number and the tile's bytes, then for each column of tiles a u32 mask (a set bit, the top one the first
    row: unchanged) and a u16 number for each clear bit. final: the screen's pens after the last frame go here"""
    n, h, w, _ = clip.shape
    tx, ty = w // 8, h // 8
    tb = TILE[fmt]
    pal, lut = study.palette(clip, fmt)
    pals = pal.astype(np.float32)
    book_px = np.zeros((K, 8, 8), np.uint8)
    book_f = np.full((K, 12), 1e9, np.float32)
    slot = 0
    shown_px = np.zeros((h, w), np.uint8)
    shown_f = np.full((ty, tx, 12), 1e9, np.float32)
    total, errs, hits, lits = 0, [], 0, 0
    t_search = 0.0
    for fr in clip:
        px = videnc.reduce(fr, fmt, pal, lut, "ordered")
        rgb = pals[px]
        c = box4(rgb)                                       # (h/4, w/4, 3)
        tf = c.reshape(ty, 2, tx, 2, 3).transpose(0, 2, 1, 3, 4).reshape(ty, tx, 12)
        diff = np.abs(tf - shown_f).mean(2)
        chg = np.argwhere(diff > thr)
        body = 4 * tx * ((ty + 31) // 32) + 2 * len(chg) + 24   # masks, indexes, the chunks' heads
        if feats is not None:
            feats.append(np.array([tf[y, x] for y, x in chg], np.float32).reshape(-1, 12))
        t0 = time.time()
        fresh, ref = [], {}
        for y, x in chg:
            v = tf[y, x]
            d = np.abs(book_f - v).mean(1)
            j = int(d.argmin())
            if d[j] <= thr:
                hits += 1
            else:
                j = slot
                slot = (slot + 1) % K
                book_px[j] = px[y * 8:y * 8 + 8, x * 8:x * 8 + 8]
                book_f[j] = v
                body += 2 + tb
                lits += 1
                if bodies is not None:
                    fresh.append((j, tile_bytes(book_px[j], tb // 8)))
            ref[(y, x)] = j
            shown_px[y * 8:y * 8 + 8, x * 8:x * 8 + 8] = book_px[j]
            shown_f[y, x] = book_f[j]
        t_search += time.time() - t0
        if bodies is not None:
            import struct
            out = bytearray(struct.pack(">H", len(fresh)))
            for j, tbts in fresh:
                out += struct.pack(">H", j) + tbts
            for x in range(tx):
                m = 0
                for y in range(ty):
                    if (y, x) not in ref:
                        m |= 1 << (31 - y)
                out += struct.pack(">L", m)
                for y in range(ty):
                    if (y, x) in ref:
                        out += struct.pack(">H", ref[(y, x)])
            bodies.append(bytes(out))
        total += 8 + body
        errs.append(float(np.abs(box4(pals[shown_px]) - box4(fr)).mean()))
    if final is not None:
        final.append(shown_px.copy())
    return {"kbs": total / n * 12.5 / 1024, "err": float(np.mean(errs)),
            "hit_pct": 100.0 * hits / max(1, hits + lits), "search_ms_frame": 1000 * t_search / n}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--secs", type=float, default=20)
    ap.add_argument("--only")
    ap.add_argument("--sizes")
    ap.add_argument("--modes", default="tile@6,tile@8,tile@12,tile@16,tile@24,vq@8,vq@12,vq@16,vq@24")
    ap.add_argument("--json")
    a = ap.parse_args()
    res = {}
    for case, src, start in study.CASES:
        if a.only and case != a.only:
            continue
        for fmt, w, h in SIZES:
            if a.sizes and "%s-%dx%d" % (fmt, w, h) not in a.sizes.split(","):
                continue
            clip = videnc.frames(os.path.join(study.CLIPS, src), start, a.secs, 12.5, w, h)
            for m in a.modes.split(","):
                mode, _, t = m.partition("@")
                thr = float(t or 8)
                r = run_tile(clip, fmt, thr) if mode == "tile" else studyq.run(clip, fmt, mode, thr)
                key = "%s %s %dx%d %s" % (case, fmt, w, h, m)
                res[key] = r
                print(key, json.dumps(r, sort_keys=True, default=lambda v: round(v, 2)), flush=True)
    if a.json:
        with open(a.json, "w") as f:
            json.dump(res, f, indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
