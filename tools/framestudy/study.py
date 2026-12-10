#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The frame-coding study (decided 10 Dec 2026): what each way of coding
the Gateway's frames would send for the corpus (docs/CORPUS.md), against
today's (aeravid's: the 16-pixel groups that changed, in runs). The
reduction is videnc.py's, which aeravid matches byte for byte.

    python3 tools/framestudy/study.py [--secs 20] [--fps 12.5] [--only CASE] [--json OUT]

Each case and size: the bytes a second at 12.5 frames a second, and how
far the screen is from the frame it should show (the trails: the mean
error, and the groups left more than 3 x the threshold off).

The ways (a token is a run's u16 skip and u16 count, as today's run):
  today    aeravid's runs: every changed group's bytes
  mask     each sent group's planes that changed only (a byte saying which)
  fill     a run of a group repeated (a flat colour: the dither's period is 4)
  up4      a run the same as the groups 4 rows above, already drawn
  move     a run copied from the old screen at the frame's motion (dx in groups, dy rows)
  tok      fill + up4 + move, the rest as today; tok+mask the rest by planes
  deflate, lz4  a frame's body packed whole (today's, and tok+mask's)
  cut      a frame where most groups change sent whole at threshold 0 (a scene cut)
  hyst     a pixel keeps its old pen while that is as near the source (fewer changes)
  near     move with groups taken within the threshold, as the threshold takes them
"""
import argparse
import json
import os
import struct
import sys
import zlib

import numpy as np
import lz4.block

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "vidbench"))
import videnc  # noqa: E402

CLIPS = os.path.join(ROOT, "build", "clips")
CASES = [("typical", "bbb480.webm", 120), ("heavy", "bbb480.webm", 360), ("zoom", "zoom.mp4", 5)]
SIZES = [("f6", 240, 135), ("f8", 240, 135), ("f8", 320, 180), ("tc16", 320, 180), ("f8", 480, 270),
         ("st4", 240, 135), ("mono", 320, 180)]
GB = {"mono": 2, "st4": 8, "f6": 12, "f8": 16, "tc16": 32}
THRESH = 8.0
HEAD = 8 + 6            # the packet's head and the V body's time and run count
MOVES = [(dy, dx) for dy in range(-12, 13) for dx in range(-2, 3) if (dy, dx) != (0, 0)]


def palette(clip, fmt):
    if fmt in ("mono", "tc16"):
        return None, None
    n = {"st4": 16, "f6": 64, "f8": 239}[fmt]
    pal = videnc.make_palette(clip, n, 4 if fmt == "st4" else 6)
    return pal, videnc.nearest_lut(pal)


def lit_bytes(gr, old, ys, x0, x1, mask):
    if not mask:
        return (x1 - x0) * gr.shape[2]
    new = gr[ys, x0:x1].reshape(x1 - x0, -1, 2)
    was = old[ys, x0:x1].reshape(x1 - x0, -1, 2)
    words = (new != was).any(-1).sum()
    return (x1 - x0) + 2 * int(words)


def runs_of(row):
    """the changed groups of a row in runs (today's merge: a gap of one
    group of 4 bytes or less copied)"""
    out = []
    x, n = 0, len(row)
    while x < n:
        if row[x]:
            s = x
            while x < n and row[x]:
                x += 1
            out.append([s, x])
        else:
            x += 1
    return out


def body_today(ch, gb):
    n = 0
    for y in range(ch.shape[0]):
        rs = runs_of(ch[y])
        merged = []
        for r in rs:
            if merged and (r[0] - merged[-1][1]) * gb <= 4:
                merged[-1][1] = r[1]
            else:
                merged.append(r)
        for a, b in merged:
            n += 4 + (b - a) * gb
    return n


def body_tok(ch, kind, gr, old, gb, mask):
    """kind per group: 0 literal, 1 fill, 2 up4, 3 move; a token run of
    other than literals shorter than two heads' worth taken as literal"""
    n = 0
    for y in range(ch.shape[0]):
        for a, b in runs_of(ch[y]):
            k = kind[y, a:b].copy()
            # (short special runs back into the literals around them)
            x = 0
            segs = []
            while x < len(k):
                s = x
                while x < len(k) and k[x] == k[s]:
                    x += 1
                segs.append([k[s], s, x])
            for sg in segs:
                if sg[0] and (sg[2] - sg[1]) * gb < 8:
                    sg[0] = 0
            merged = []
            for sg in segs:
                if merged and merged[-1][0] == sg[0] == 0:
                    merged[-1][2] = sg[2]
                else:
                    merged.append(sg)
            for kk, s, e in merged:
                if kk == 0:
                    n += 4 + lit_bytes(gr, old, y, a + s, a + e, mask)
                elif kk == 1:
                    n += 4 + gb
                else:
                    n += 4
    return n


def group_err(rgb_a, rgb_b, upr):
    h = rgb_a.shape[0]
    return np.abs(rgb_a.astype(np.int16) - rgb_b).reshape(h, upr, 16, 3).mean((-1, -2))


def shifted(a, dy, dx, fill=0):
    """a[y + dy, x + dx] where it is inside, else fill"""
    out = np.full_like(a, fill)
    h, w = a.shape[:2]
    ys, yd = (slice(dy, h), slice(0, h - dy)) if dy >= 0 else (slice(0, h + dy), slice(-dy, h))
    xs, xd = (slice(dx, w), slice(0, w - dx)) if dx >= 0 else (slice(0, w + dx), slice(-dx, w))
    out[yd, xd] = a[ys, xs]
    return out


def run(clip, fmt, mode):
    """one pass: mode today, cut, hyst or near; the sizes and the error"""
    n, h, w, _ = clip.shape
    upr, gb = w // 16, GB[fmt]
    pal, lut = palette(clip, fmt)
    vfmt = fmt
    shown = np.zeros((h, upr, gb), np.uint8)
    shown_rgb = shown_px = None
    acc = {k: 0 for k in ("today", "mask", "fill", "up4", "move", "tok", "tokmask", "deflate", "lz4", "tok_deflate")}
    errs, trails, moves = [], [], 0
    for i, fr in enumerate(clip):
        px = videnc.reduce(fr, vfmt, pal, lut, "ordered")
        if mode == "hyst" and shown_px is not None and fmt not in ("mono",):
            src = fr.astype(np.int16)
            e_new = np.abs(videnc.rgb_of(px, vfmt, pal) - src).sum(-1)
            e_old = np.abs(videnc.rgb_of(shown_px, vfmt, pal) - src).sum(-1)
            px = np.where(e_old <= e_new + 24, shown_px, px)
        gr = videnc.to_groups(px, vfmt) if fmt != "tc16" else videnc.to_groups(px, "tc16")
        rgb = videnc.rgb_of(px, vfmt, pal)
        if shown_rgb is None:
            ch = np.ones((h, upr), bool)
        else:
            err = group_err(rgb, shown_rgb, upr)
            ch = err > THRESH if fmt != "mono" else (gr != shown).any(-1)
            if mode == "cut" and ch.mean() > 0.6:
                ch = (gr != shown).any(-1)
        # the screen as it will be: today's groups put in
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
        # the frame's motion: the old screen's offset the most changed groups match
        best, bestn, mv = None, 0, np.zeros((h, upr), bool)
        if shown_rgb is not None and ch.any():
            for dy, dx in MOVES:
                if mode == "near":
                    srgb = shifted(shown_rgb, dy, dx * 16, fill=-999)
                    m = group_err(rgb, srgb, upr) <= THRESH
                else:
                    m = (shifted(shown, dy, dx) == gr).all(-1)
                m &= ch
                c = int(m.sum())
                if c > bestn:
                    best, bestn, mv = (dy, dx), c, m
        if bestn:
            moves += 1
        kind[ch & fill] = 1
        kind[ch & up4] = 2
        kind[mv] = 3
        acc["today"] += HEAD + body_today(ch, gb)
        if fmt not in ("tc16",):
            acc["mask"] += HEAD + body_tok(ch, np.zeros_like(kind), tgt, shown, gb, True)
        k1 = np.where(kind == 1, 1, 0).astype(np.int8)
        acc["fill"] += HEAD + body_tok(ch, k1, tgt, shown, gb, False)
        k2 = np.where(kind == 2, 2, np.where(kind == 1, 1, 0)).astype(np.int8)
        acc["up4"] += HEAD + body_tok(ch, k2, tgt, shown, gb, False)
        k3 = np.where(kind == 3, 3, 0).astype(np.int8)
        acc["move"] += HEAD + 4 + body_tok(ch, k3, tgt, shown, gb, False)
        acc["tok"] += HEAD + 4 + body_tok(ch, kind, tgt, shown, gb, False)
        tm = body_tok(ch, kind, tgt, shown, gb, fmt not in ("tc16",))
        acc["tokmask"] += HEAD + 4 + tm
        # (the packed ones: the body's bytes themselves, today's)
        body = bytearray()
        for y in range(h):
            for a, b in runs_of(ch[y]):
                body += struct.pack(">HH", a, b - a) + gr[y, a:b].tobytes()
        acc["deflate"] += HEAD + len(zlib.compress(bytes(body), 6))
        acc["lz4"] += HEAD + len(lz4.block.compress(bytes(body), store_size=False))
        # (tok+mask's packed: its literals' changed words, the rest as heads)
        tb = bytearray()
        for y in range(h):
            for a, b in runs_of(ch[y]):
                for x in range(a, b):
                    if kind[y, x] == 0:
                        new = tgt[y, x].reshape(-1, 2)
                        was = shown[y, x].reshape(-1, 2)
                        d = (new != was).any(-1)
                        tb += bytes([int(np.packbits(d)[0]) if len(d) <= 8 else 0]) + new[d].tobytes()
                    else:
                        tb += b"\x80"
        acc["tok_deflate"] += HEAD + 4 + len(zlib.compress(bytes(tb), 6))
        # the screen after: near moves bring the old screen's colours
        new_rgb = rgb if shown_rgb is None else shown_rgb.copy()
        if shown_rgb is not None:
            sel = np.repeat(ch, 16, axis=1)
            new_rgb[sel] = rgb[sel]
            if mode == "near" and bestn:
                srgb = shifted(shown_rgb, best[0], best[1] * 16, fill=0)
                sm = np.repeat(mv, 16, axis=1)
                new_rgb[sm] = srgb[sm]
        shown = tgt
        shown_rgb = new_rgb
        if mode == "hyst" or shown_px is None:
            shown_px = px.copy()
        else:
            sp = np.repeat(ch, 16, axis=1)
            shown_px[sp] = px[sp]
        ge = group_err(rgb, shown_rgb, upr)
        errs.append(float(ge.mean()))
        trails.append(float((ge > 3 * THRESH).mean()))
    kbs = {k: v / n * 12.5 / 1024 for k, v in acc.items()}
    return {"kbs": kbs, "err": float(np.mean(errs)), "trail_pct": 100 * float(np.mean(trails)),
            "moved_frames": moves}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--secs", type=float, default=20)
    ap.add_argument("--fps", type=float, default=12.5)
    ap.add_argument("--only")
    ap.add_argument("--sizes")
    ap.add_argument("--modes", default="today,cut,hyst,near")
    ap.add_argument("--json")
    a = ap.parse_args()
    res = {}
    for case, src, start in CASES:
        if a.only and case != a.only:
            continue
        for fmt, w, h in SIZES:
            if a.sizes and "%s-%dx%d" % (fmt, w, h) not in a.sizes.split(","):
                continue
            clip = videnc.frames(os.path.join(CLIPS, src), start, a.secs, a.fps, w, h)
            for mode in a.modes.split(","):
                r = run(clip, fmt, mode)
                key = "%s %s %dx%d %s" % (case, fmt, w, h, mode)
                res[key] = r
                print(key, json.dumps(r, sort_keys=True, default=lambda v: round(v, 1)), flush=True)
    if a.json:
        with open(a.json, "w") as f:
            json.dump(res, f, indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
