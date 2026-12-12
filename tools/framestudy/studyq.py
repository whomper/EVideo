#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The frame-coding study's second part: the ways that change what the
screen shows, each judged against the film itself. study.py's ways send
the same screen as today in fewer bytes; these send a screen near it:

  today@T  today's, the threshold T (8 aeravid's own; videogate raises it
           to 32 when the link can't carry the frames: the trails)
  hyst     a pixel keeps its old pen while that is as near the source
  vq       a codebook of groups both ends keep (K of them, the oldest
           replaced first): a changed group near one already sent goes as
           its u16 number, the Atari copying the group from its book; one
           near none goes whole and joins the book
  vq+hyst  the two together
  cell     today's, a group changed by its cells' average colour (as vq
           judges), not pixel by pixel

Each: the bytes a second at 12.5 frames a second, and the screen's error
against the film: the mean difference of 4 x 4 pixels' average colour
(the dither's cell), 0-255 a gun, over every frame (the dither alone, at
threshold 0, leaves about 2-3).

    python3 tools/framestudy/studyq.py [--secs 20] [--only CASE] [--sizes f8-240x135,...] [--json OUT]
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import study  # noqa: E402
import videnc  # noqa: E402

K = 4096


def box4(a):
    h, w = a.shape[0] // 4 * 4, a.shape[1] // 4 * 4
    return a[:h, :w].reshape(h // 4, 4, w // 4, 4, 3).astype(np.float32).mean((1, 3))


def cells(rgb, upr):
    """each group's four 4-pixel cells' mean colour: (h, upr, 12)"""
    h = rgb.shape[0]
    return rgb.reshape(h, upr, 4, 4, 3).astype(np.float32).mean(3).reshape(h, upr, 12)


def run(clip, fmt, mode, thresh=8.0, bodies=None, feats=None, reset=0):
    """reset: the book cleared each so many frames (the kept pictures' points)"""
    """bodies: a list each frame's vq body is put in (fsdump.py's VQ)"""
    n, h, w, _ = clip.shape
    upr, gb = w // 16, study.GB[fmt]
    pal, lut = study.palette(clip, fmt)
    shown = np.zeros((h, upr, gb), np.uint8)
    shown_rgb = shown_px = None
    vq = mode.startswith("vq")
    hyst = "hyst" in mode
    cb_feat = np.full((K, 12), 1e9, np.float32)
    cb_bytes = np.zeros((K, gb), np.uint8)
    cb_rgb = np.zeros((K, 16, 3), np.int16)
    slot = 0
    total, errs, hits, lits = 0, [], 0, 0
    for fi, fr in enumerate(clip):
        if reset and fi and fi % reset == 0:
            cb_feat[:] = 1e9
            slot = 0
        px = videnc.reduce(fr, fmt, pal, lut, "ordered")
        if hyst and shown_px is not None:
            src = fr.astype(np.int16)
            e_new = np.abs(videnc.rgb_of(px, fmt, pal) - src).sum(-1)
            e_old = np.abs(videnc.rgb_of(shown_px, fmt, pal) - src).sum(-1)
            px = np.where(e_old <= e_new + 24, shown_px, px)
        gr = videnc.to_groups(px, fmt)
        rgb = videnc.rgb_of(px, fmt, pal)
        if shown_rgb is None:
            ch = np.ones((h, upr), bool)
            shown_rgb = np.zeros_like(rgb)
            shown_px = np.zeros_like(px)
        elif fmt == "mono" and not vq:
            ch = (gr != shown).any(-1)
        elif vq or mode == "cell":
            # (as the book matches: the cells' average colour)
            ch = np.abs(cells(rgb, upr) - cells(shown_rgb, upr)).mean(-1) > thresh
        else:
            ch = study.group_err(rgb, shown_rgb, upr) > thresh
        ys, xs = np.nonzero(ch)
        # the runs' heads, as today's (u16 skip, u16 count)
        heads = sum(len(study.runs_of(ch[y])) for y in range(h))
        body = 6 + 4 * heads
        new_bytes = gr[ys, xs]
        new_rgb = rgb.reshape(h, upr, 16, 3)[ys, xs]
        tok = {}
        if vq and len(ys):
            feat = cells(rgb, upr)[ys, xs]
            if feats is not None:
                feats.append(feat.astype(np.float32))
            # (the book as the frame began: the near one for each)
            best = np.empty(len(ys), np.int32)
            bd = np.empty(len(ys), np.float32)
            for i in range(0, len(ys), 512):
                d = np.abs(feat[i:i + 512, None, :] - cb_feat[None]).mean(-1)
                best[i:i + 512] = d.argmin(1)
                bd[i:i + 512] = d.min(1)
            fresh_f, fresh_i = [], []
            for j in range(len(ys)):
                if bd[j] <= thresh:
                    k = best[j]
                else:
                    k = -1
                    if fresh_f:
                        d = np.abs(np.array(fresh_f) - feat[j]).mean(-1)
                        m = int(d.argmin())
                        if d[m] <= thresh:
                            k = fresh_i[m]
                    if k < 0:
                        # whole, into the book
                        k = slot
                        slot = (slot + 1) % K
                        cb_feat[k] = feat[j]
                        cb_bytes[k] = new_bytes[j]
                        cb_rgb[k] = new_rgb[j]
                        fresh_f.append(feat[j])
                        fresh_i.append(k)
                        body += 2 + gb
                        lits += 1
                        tok[(ys[j], xs[j])] = (0x8000 | k, new_bytes[j].tobytes())
                        continue
                body += 2
                hits += 1
                tok[(ys[j], xs[j])] = (int(k), b"")
                new_bytes[j] = cb_bytes[k]
                new_rgb[j] = cb_rgb[k]
        else:
            body += len(ys) * gb
        if bodies is not None:
            import struct
            runs = [(y, a, b) for y in range(h) for a, b in study.runs_of(ch[y])]
            out = bytearray(struct.pack(">hhH", 0, 0, len(runs)))
            pos = 0
            for y, a, b in runs:
                out += struct.pack(">HH", y * upr + a - pos, (b - a) | 4 << 13)
                pos = y * upr + b
                for x in range(a, b):
                    if vq:
                        e, lit = tok[(y, x)]
                        out += struct.pack(">H", e) + lit
                    else:
                        out += struct.pack(">H", 0x8000) + gr[y, x].tobytes()
            bodies.append(bytes(out))
        shown[ys, xs] = new_bytes
        srgb = shown_rgb.reshape(h, upr, 16, 3)
        srgb[ys, xs] = new_rgb
        shown_rgb = srgb.reshape(h, w, 3)
        sp = shown_px.reshape(h, upr, 16)
        sp[ys, xs] = px.reshape(h, upr, 16)[ys, xs]
        total += 8 + body
        errs.append(float(np.abs(box4(shown_rgb) - box4(fr)).mean()))
    r = {"kbs": total / n * 12.5 / 1024, "err": float(np.mean(errs)), "err_p95": float(np.percentile(errs, 95))}
    if vq:
        r["hit_pct"] = 100.0 * hits / max(1, hits + lits)
    return r


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--secs", type=float, default=20)
    ap.add_argument("--only")
    ap.add_argument("--sizes")
    ap.add_argument("--modes", default="today@0,today@8,today@12,today@16,today@24,today@32,cell@6,cell@8,cell@12,hyst@8,vq@6,vq@8,vq@12")
    ap.add_argument("--json")
    a = ap.parse_args()
    res = {}
    for case, src, start in study.CASES:
        if a.only and case != a.only:
            continue
        for fmt, w, h in study.SIZES:
            if a.sizes and "%s-%dx%d" % (fmt, w, h) not in a.sizes.split(","):
                continue
            clip = videnc.frames(os.path.join(study.CLIPS, src), start, a.secs, 12.5, w, h)
            for m in a.modes.split(","):
                mode, _, t = m.partition("@")
                r = run(clip, fmt, mode, float(t or 8))
                key = "%s %s %dx%d %s" % (case, fmt, w, h, m)
                res[key] = r
                print(key, json.dumps(r, sort_keys=True), flush=True)
    if a.json:
        with open(a.json, "w") as f:
            json.dump(res, f, indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
