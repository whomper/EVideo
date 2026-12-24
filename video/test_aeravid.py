#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""aeravid against AERA-Atari's videnc.py (common/tests/vidbench), the
reference the Gateway's pictures are measured by: the same frames and the
same palette give the same frames' bytes, for every format the two share;
the formats videnc.py lacks (st2, f6, c8) and the palette aeravid chooses
by itself are checked by decoding what it sends.

    python3 video/test_aeravid.py [AERAVID]     (make test builds it)

Needs ffmpeg, numpy and Pillow (videnc.py's own needs). The clip is
ffmpeg's testsrc2 and a moving gradient: made here, nothing fetched.
"""
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "common", "tests", "vidbench"))
import videnc  # noqa: E402

AERAVID = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "build", "host", "aeravid")
GB = {"mono": 2, "st2": 4, "st4": 8, "f6": 12, "f8": 16, "tc16": 32, "c8": 16}
PLANES = {"mono": 1, "st2": 2, "st4": 4, "f6": 6, "f8": 8}
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def packets(data):
    out, i = [], 0
    while i < len(data):
        t, fl, _, n = struct.unpack(">BBHL", data[i:i + 8])
        out.append((chr(t), fl, data[i + 8:i + 8 + n]))
        i += 8 + n
    return out


def run(fmt, clip, thresh, pal=None, fps=12.5, vq=False, clear=(), whole=(), band=0, tiles=None):
    """clear: the frames whose head asks the book cleared (--vq); whole: a whole picture (the refresh)"""
    n, h, w, _ = clip.shape
    args = [AERAVID, fmt, str(w), str(h)] + (["--vq"] if vq else []) + (["--band", str(band)] if band else []) + (["--tiles", tiles] if tiles else [])
    tmp = None
    if pal is not None:
        tmp = tempfile.NamedTemporaryFile(delete=False)
        tmp.write(pal.astype(np.uint8).tobytes())
        tmp.close()
        args += ["--pal", tmp.name]
    feed = b""
    for i, fr in enumerate(clip):
        feed += b"F" + bytes([(1 if i in clear else 0) | (2 if i in whole else 0)]) + struct.pack(">HL", int(round(thresh * 16)),
                                                                     int(i * 1000 / fps)) + fr.tobytes()
    feed += b"Q"
    r = subprocess.run(args, input=feed, stdout=subprocess.PIPE, check=True)
    if tmp:
        os.unlink(tmp.name)
    return packets(r.stdout)


def groups_in(p, gb):
    """the groups a V or Q frame sends"""
    t, _, body = p
    runs = struct.unpack(">H", body[4:6])[0]
    i = 6
    n = 0
    for _ in range(runs):
        cnt = struct.unpack(">H", body[i + 2:i + 4])[0]
        i += 4
        n += cnt
        if t == "V":
            i += cnt * gb
        else:
            for _ in range(cnt):
                e = struct.unpack(">H", body[i:i + 2])[0]
                i += 2 + (gb if e & 0x8000 else 0)
    return n


def screen(pk, fmt, w, h):
    """the frames played as the Atari plays them: each V's runs into the screen's groups"""
    upr, gb = w // 16, GB[fmt]
    scr = bytearray(upr * h * gb)
    for t, _, body in pk:
        if t != "V":
            continue
        runs = struct.unpack(">H", body[4:6])[0]
        i, pos = 6, 0
        for _ in range(runs):
            skip, cnt = struct.unpack(">HH", body[i:i + 4])
            pos += skip
            assert pos + cnt <= upr * h, "a run past the picture"
            scr[pos * gb:(pos + cnt) * gb] = body[i + 4:i + 4 + cnt * gb]
            i += 4 + cnt * gb
            pos += cnt
        assert i == len(body), "a frame's length"
    return bytes(scr)


def screen_t(pk, fmt, w, h):
    """V and T frames played: the picture's groups, f6's as the screen's 16 bytes. T by the packet's layout
    (DESIGN.md 3.2), independent of the C: the new tiles into the book of 2048, then each named tile, 8 rows of
    one byte a plane, onto the groups"""
    upr, gb = w // 16, GB[fmt]
    gout = 16 if fmt == "f6" else gb
    planes, tb = gb // 2, 4 * gb
    scr = bytearray(upr * h * gout)
    if fmt == "f6":
        for g in range(upr * h):
            scr[g * 16 + 12:g * 16 + 16] = b"\xff" * 4    # (the screen's planes 6 and 7, pens 192-255)
    book = [bytes(tb)] * 2048
    gx, gy = w // 8, h // 8
    for t, _, body in pk:
        if t == "V":
            runs = struct.unpack(">H", body[4:6])[0]
            i, pos = 6, 0
            for _ in range(runs):
                skip, cnt = struct.unpack(">HH", body[i:i + 4])
                pos += skip
                for g in range(cnt):
                    d = body[i + 4 + g * gb:i + 4 + (g + 1) * gb]
                    if fmt == "f6":
                        d += b"\xff" * 4
                    scr[(pos + g) * gout:(pos + g + 1) * gout] = d
                i += 4 + cnt * gb
                pos += cnt
            continue
        if t != "T":
            continue
        n = struct.unpack(">H", body[4:6])[0]
        i = 6
        for _ in range(n):
            k = struct.unpack(">H", body[i:i + 2])[0]
            assert k < 2048
            book[k] = body[i + 2:i + 2 + tb]
            i += 2 + tb
        for x in range(gx):
            for y0 in range(0, gy, 32):
                m = struct.unpack(">L", body[i:i + 4])[0]
                i += 4
                for r in range(32):
                    bit = m >> (31 - r) & 1
                    if y0 + r >= gy:
                        assert bit, "a mask's bit past the last row"
                        continue
                    if bit:
                        continue
                    k = struct.unpack(">H", body[i:i + 2])[0]
                    i += 2
                    tile = book[k]
                    for row in range(8):
                        base = ((y0 + r) * 8 + row) * upr * gout + (x >> 1) * gout + (x & 1)
                        for q in range(gout // 2):
                            scr[base + 2 * q] = tile[row * planes + q] if q < planes else 0xff
        assert i == len(body) or i + 1 == len(body), "a T frame's length"
    return bytes(scr)


def screen_q(pk, fmt, w, h):
    """the frames played as the Atari plays a Q stream (--vq): each group the book's, or its
    bytes put in the book; a number refers to a place put since the book was last cleared.
    (the screen, the frames' flags)"""
    upr, gb = w // 16, GB[fmt]
    scr = bytearray(upr * h * gb)
    book = {}
    phase = {}
    flags = []
    for t, fl, body in pk:
        if t != "Q":
            continue
        flags.append(fl)
        if fl & 2:
            book = {}
        runs = struct.unpack(">H", body[4:6])[0]
        i, pos = 6, 0
        for _ in range(runs):
            skip, cnt = struct.unpack(">HH", body[i:i + 4])
            i += 4
            pos += skip
            assert pos + cnt <= upr * h, "a run past the picture"
            for k in range(cnt):
                e = struct.unpack(">H", body[i:i + 2])[0]
                i += 2
                if e & 0x8000:
                    g = body[i:i + gb]
                    i += gb
                    assert (e & 0x7fff) < 4096, "a place past the book"
                    book[e & 0x7fff] = g
                    phase[e & 0x7fff] = (pos + k) // upr & 3
                else:
                    assert e in book, "a number not in the book (cleared or never put)"
                    assert phase[e] == (pos + k) // upr & 3, "a group put on a row of another dither phase"
                    g = book[e]
                scr[(pos + k) * gb:(pos + k + 1) * gb] = g
            pos += cnt
        assert i == len(body), "a frame's length"
    return bytes(scr), flags


def screen_q_twice(pk, fmt, w, h):
    """as 0.12's player drew a Q stream: each frame applied to the picture in memory (and
    the book), then again to the screen, its numbers read from the book as the frame had
    left it (the screen)"""
    upr, gb = w // 16, GB[fmt]
    scr = bytearray(upr * h * gb)
    book = {}
    for t, fl, body in pk:
        if t != "Q":
            continue
        if fl & 2:
            book = {}
        for second in (False, True):
            runs = struct.unpack(">H", body[4:6])[0]
            i, pos = 6, 0
            for _ in range(runs):
                skip, cnt = struct.unpack(">HH", body[i:i + 4])
                i += 4
                pos += skip
                for k in range(cnt):
                    e = struct.unpack(">H", body[i:i + 2])[0]
                    i += 2
                    if e & 0x8000:
                        g = body[i:i + gb]
                        i += gb
                        book[e & 0x7fff] = g
                    else:
                        g = book[e]
                    if second:
                        scr[(pos + k) * gb:(pos + k + 1) * gb] = g
                pos += cnt
    return bytes(scr)


def named_then_taken(pk, gb):
    """the groups a Q frame names by a place the same frame then puts a new group in"""
    n = 0
    for t, _, body in pk:
        if t != "Q":
            continue
        runs = struct.unpack(">H", body[4:6])[0]
        i, seq = 6, []
        for _ in range(runs):
            cnt = struct.unpack(">H", body[i + 2:i + 4])[0]
            i += 4
            for _ in range(cnt):
                e = struct.unpack(">H", body[i:i + 2])[0]
                i += 2 + (gb if e & 0x8000 else 0)
                seq.append(e)
        put_later = set()
        for e in reversed(seq):
            if e & 0x8000:
                put_later.add(e & 0x7fff)
            elif e in put_later:
                n += 1
    return n


def colours_of(scr, fmt, w, h, pal):
    """the screen as colours (h, w, 3)"""
    if fmt == "tc16":
        p = np.frombuffer(scr, ">u2").reshape(h, w).astype(np.int32)
        return np.stack([(p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31], -1)
    return pal[pixels(scr, fmt, w, h)].astype(np.int32)


def cell_err(a, b):
    """the mean difference of 4 x 4 cells' average colour (docs/FRAMESTUDY.md's error)"""
    h, w = a.shape[0] // 4 * 4, a.shape[1] // 4 * 4
    f = lambda x: x[:h, :w].reshape(h // 4, 4, w // 4, 4, 3).astype(np.float32).mean((1, 3))
    return float(np.abs(f(a) - f(b)).mean())


def pixels(scr, fmt, w, h):
    """the screen's groups back to pen numbers (planar formats)"""
    upr, gb, pl = w // 16, GB[fmt], PLANES[fmt]
    a = np.frombuffer(scr, ">u2").reshape(h, upr, gb // 2)
    bits = (a[..., :, None] >> np.arange(15, -1, -1)) & 1          # h, upr, planes, 16
    v = sum(bits[:, :, p, :].astype(np.int32) << p for p in range(pl))
    return v.reshape(h, w)


def main():
    work = tempfile.mkdtemp()
    src = os.path.join(work, "clip.mkv")
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=640x400:rate=25:duration=3",
                    "-f", "lavfi", "-i", "gradients=size=640x400:rate=25:duration=3:speed=0.05:seed=7",
                    "-filter_complex", "[0][1]blend=all_mode=average", "-c:v", "ffv1", src], check=True)
    for fmt in ("mono", "st4", "f8", "tc16"):
        for size in ((320, 200), (160, 96)):
            w, h = size
            clip = videnc.frames(src, 0, 2, 12.5, w, h)
            pal, lut = videnc.palette_for(clip, fmt)
            thresh = 0 if fmt == "mono" else 8
            want, _ = videnc.encode(clip, fmt, pal, lut, "ordered", thresh, False)
            got = [p for p in run(fmt, clip, thresh, pal) if p[0] == "V"]
            same = len(got) == len(want) and all(g[2][4:] == r[4:] for g, r in zip(got, want))
            first_bad = next((i for i, (g, r) in enumerate(zip(got, want)) if g[2][4:] != r[4:]), None)
            check(same, "%s %dx%d: %d frames as videnc.py's, byte for byte%s" % (
                fmt, w, h, len(want), "" if same else " (first differing frame %s)" % first_bad))
    # aeravid's own palette, and the formats videnc.py lacks: what it sends decodes to its own reduction
    for fmt in ("st2", "st4", "f6", "f8", "c8"):
        w, h = 160, 96
        clip = videnc.frames(src, 0, 2, 12.5, w, h)
        pk = run(fmt, clip, 0)
        check(pk[0][0] == "P", "%s: the palette first" % fmt)
        first, n = struct.unpack(">HH", pk[0][2][:4])
        check(first == {"f6": 192, "c8": 192, "f8": 16}.get(fmt, 0) and n == {"st2": 4, "st4": 16, "f6": 64, "f8": 239, "c8": 64}[fmt],
              "%s: the palette's pens %d, %d of them" % (fmt, first, n))
        pal = np.frombuffer(pk[0][2][4:], np.uint8).reshape(n, 3)
        bits = 4 if fmt in ("st2", "st4") else 6
        lv = (1 << bits) - 1
        check(set(int(v) for v in pal.reshape(-1)) <= {k * 255 // lv for k in range(lv + 1)}, "%s: the palette at %d bits a gun" % (fmt, bits))
        if fmt == "st4":
            check(list(pal[0]) == [255, 255, 255] and list(pal[-1]) == [0, 0, 0],
                  "st4: the first pen white and the last black (the strip's pens 0 and 1)")
        if fmt == "st2":
            sums = [int(c.sum()) for c in pal]
            check(sums == sorted(sums, reverse=True), "st2: the lightest pen first, the darkest last (the strip's pens 0 and 1)")
        scr = screen(pk, fmt, w, h)
        if fmt == "c8":
            v = np.frombuffer(scr, np.uint8).reshape(h, w)
            ok = v.min() >= 192
        elif fmt == "f8":
            # (registers 16-254 the picture's, 0-15 and 255 GEM's: never on the screen)
            v = pixels(scr, fmt, w, h)
            ok = v.min() >= 16 and v.max() <= 254
            check(ok, "f8: only registers 16 to 254 on the screen (%d to %d), GEM's left alone" % (v.min(), v.max()))
            v = v - 16
        else:
            v = pixels(scr, fmt, w, h)
            ok = v.max() < n
        # the last frame as aeravid reduced it, by videnc.py with aeravid's palette and threshold 0: exact
        lut = videnc.nearest_lut(pal)
        ref = videnc.reduce(clip[-1], "st4" if n <= 16 else "f8", pal, lut, "ordered")
        if fmt == "c8":
            ref = ref.astype(np.int32) + 192
        check(ok and np.array_equal(v, ref), "%s: the screen after the last frame is its reduction, exactly" % fmt)
        means = np.abs(pal[ref - (192 if fmt == "c8" else 0)].astype(int) - clip[-1].astype(int)).mean()
        check(means < (45 if n == 4 else 30), "%s: the picture is near the frame (mean error %.1f a gun)" % (fmt, means))
    # the codebook (--vq, decided 12 Dec 2026): what it sends plays as the Atari plays it, every
    # number in the book since its last clearing; the picture near the frame; fewer bytes than V's
    for fmt in ("st4", "f6", "f8", "tc16"):
        w, h = 160, 96
        clip = videnc.frames(src, 0, 2, 12.5, w, h)
        pal = None if fmt == "tc16" else videnc.make_palette(clip, {"st4": 16, "f6": 64, "f8": 256}[fmt],
                                                               4 if fmt == "st4" else 6)
        try:
            scr, flags = screen_q(run(fmt, clip, 8, pal, vq=True, clear=(10,)), fmt, w, h)
            ok = True
        except AssertionError as e:
            ok, scr, flags = False, None, []
            print("     ", e)
        check(ok and len(flags) == len(clip), "%s --vq: %d frames, each group the book's or put in it" % (fmt, len(flags)))
        check([i for i, f in enumerate(flags) if f & 2] == [0, 10] and flags[0] & 1,
              "%s --vq: the book cleared at the first frame and where asked (frame 10)" % fmt)
        if scr:
            e = cell_err(colours_of(scr, fmt, w, h, pal), clip[-1])
            ev = cell_err(colours_of(screen(run(fmt, clip, 8, pal), fmt, w, h), fmt, w, h, pal), clip[-1])
            check(e < ev + 4, "%s --vq: the last picture near the frame (error %.1f; V's %.1f)" % (fmt, e, ev))
        bq = sum(len(p[2]) + 8 for p in run(fmt, clip, 8, pal, vq=True))
        bv = sum(len(p[2]) + 8 for p in run(fmt, clip, 8, pal))
        check(bq < bv, "%s --vq: fewer bytes than V's (%d < %d)" % (fmt, bq, bv))
    # a busy picture that fills the book of 4096 within a block (decided 13 Dec 2026: dashes over
    # the still parts, 0.12): two patterns of noise over a gradient, the first again with its bands
    # of 4 rows the other way up, so that a frame names groups the book put last and, further down,
    # puts new ones in their places. The player draws the screen from the picture in memory
    # (player.c copy_runs), not by reading the book a second time
    w, h = 320, 192
    rng = np.random.default_rng(13)
    grad = np.zeros((h, w, 3), np.uint8)
    grad[:] = np.linspace(40, 220, w, dtype=np.uint8)[None, :, None]
    pats = []
    for k in range(2):
        f = grad.copy()
        f[h // 3:, :] = rng.integers(0, 256, (h - h // 3, w, 3), dtype=np.uint8)
        pats.append(f)
    flipped = pats[0].reshape(h // 4, 4, w, 3)[::-1].reshape(h, w, 3)
    clip = np.stack([pats[0], pats[1], flipped, pats[1]] * 3)
    pal = videnc.make_palette(clip, 256, 6)
    pk = run("f8", clip, 8, pal, vq=True)
    named = named_then_taken(pk, GB["f8"])
    q3 = [p for p in pk if p[0] == "Q"][:3]     # (up to the frame with its bands the other way up)
    one, _ = screen_q(q3, "f8", w, h)
    two = screen_q_twice(q3, "f8", w, h)
    check(named > 0, "f8 --vq, the book full: frames name places they then take again (%d groups)" % named)
    check(one != two, "f8 --vq, the book full: read twice, the screen comes out otherwise (0.12's dashes)")
    # the refresh (head bit 1): that frame whole, every group, its flag 1 set; with --vq the book cleared too
    clip = videnc.frames(src, 0, 2, 12.5, 160, 96)
    for vqm in (False, True):
        pk = [p for p in run("st4", clip, 8, None if False else videnc.make_palette(clip, 16, 4), vq=vqm, whole=(12,))
              if p[0] in "VQ"]
        f = pk[12]
        cnt = groups_in(f, GB["st4"])
        check(f[1] & 1 and cnt == 10 * 96 and (not vqm or f[1] & 2) and
              not (pk[11][1] & 1) and not (pk[13][1] & 1),
              "the refresh (%s): frame 12 whole (flags %d, %d groups), its neighbours not" % ("Q" if vqm else "V", f[1], cnt))
    for fmt in ("mono", "c8", "st2"):
        r = subprocess.run([AERAVID, fmt, "160", "96", "--vq"], input=b"Q", capture_output=True)
        check(r.returncode == 2, "%s --vq: refused (no codebook for it)" % fmt)
    # a frame left out costs nothing: the next carries the change, and the screen ends the same
    clip = videnc.frames(src, 0, 2, 12.5, 160, 96)
    pal, lut = videnc.palette_for(clip, "st4")
    full = screen(run("st4", clip, 0, pal), "st4", 160, 96)
    some = screen(run("st4", np.concatenate([clip[:-1:3], clip[-1:]]), 0, pal), "st4", 160, 96)
    check(full == some, "frames left out: the last screen the same as with every frame")
    # --band (videogate 1.9): a change too small for the threshold, unsent frame after frame, is sent within
    # N frames, a different Nth of the rows exact each time round; every group once, then nothing more
    base = clip[0]
    dim = np.stack([base] + [np.clip(base.astype(int) + 6, 0, 255).astype(np.uint8)] * 5)
    for vqm in (False, True):
        gb_ = (lambda pk: [groups_in(p, GB["st4"]) for p in pk if p[0] == ("Q" if vqm else "V")])
        none = gb_(run("st4", dim, 16, pal, vq=vqm))
        band4 = gb_(run("st4", dim, 16, pal, vq=vqm, band=4))
        band1 = gb_(run("st4", dim, 16, pal, vq=vqm, band=1))
        # (a handful of groups jump a palette step with the +6 whatever the threshold: the reduced colour is
        # compared; the clip is ffmpeg's, a little different each run)
        check(sum(none[1:]) <= 24 and all(g > 40 for g in band4[1:5]) and band4[5] == 0 and sum(band4[1:]) <= 10 * 96
              and band1[1] > 100 and sum(band1[2:]) == 0,
              "--band%s: a change under the threshold sent within 4 frames (%s), all at once with 1 (%s), "
              "never without it (%s)" % (" --vq" if vqm else "", band4[1:], band1[1:], none[1:]))
    # the threshold, raised: fewer bytes
    b8 = sum(len(p[2]) for p in run("st4", clip, 8, pal))
    b16 = sum(len(p[2]) for p in run("st4", clip, 16, pal))
    check(b16 < b8, "threshold 16 sends less than 8 (%d < %d bytes)" % (b16, b8))
    # the times come back as given
    pk = run("mono", clip[:5], 0)
    check([struct.unpack(">L", p[2][:4])[0] for p in pk] == [0, 80, 160, 240, 320], "the frames' times")
    # bad input: refused, not crashed
    r = subprocess.run([AERAVID, "st4", "100", "96"], input=b"Q", capture_output=True)
    check(r.returncode == 2, "a width not a multiple of 16 refused")
    r = subprocess.run([AERAVID, "st4", "160", "96"], input=b"F\0\0\0\0\0\0\0" + bytes(100), capture_output=True)
    check(r.returncode == 2 and not r.stdout, "a frame cut short: refused, nothing sent")
    # "W", a window of the frames to come (videogate 1.11): the palette from them, before the first frame, and a
    # new one where 25% nearer; two scenes, a dark blue one and then a bright orange and green one
    rng = np.random.default_rng(7)
    def scene(base, n):
        g = np.linspace(0, 1, 240 * 136, dtype=np.float32).reshape(136, 240, 1)
        fr = np.clip(np.array(base, np.float32)[None, None] * (0.5 + 0.5 * g) + rng.normal(0, 3, (136, 240, 3)), 0, 255)
        return [fr.astype(np.uint8)] * n
    A, B = scene((20, 40, 160), 25), scene((250, 140, 20), 25)
    clip = np.array(A + B)
    def wrun(fmt, windows, vq=False):
        args = [AERAVID, fmt, "240", "136"] + (["--vq"] if vq else [])
        feed = b""
        for i, fr in enumerate(clip):
            if i in windows:
                feed += b"W" + bytes([len(windows[i])]) + b"".join(f.tobytes() for f in windows[i])
            feed += b"F" + bytes([0]) + struct.pack(">HL", 8 * 16, i * 80) + fr.tobytes()
        feed += b"Q"
        return packets(subprocess.run(args, input=feed, stdout=subprocess.PIPE, check=True).stdout)
    for fmt in ("st4", "f8"):
        pk = wrun(fmt, {0: A[:6], 25: B[:6]})
        ps = [i for i, p in enumerate(pk) if p[0] == "P"]
        fr = [p for p in pk if p[0] in "VQ"]
        check(len(ps) == 2 and ps[1] > 1, "%s: a window before the first frame and one at the cut: two palettes, the second in the stream (%d)" % (fmt, len(ps)))
        if len(ps) == 2:
            groups_total = (240 // 16) * 136
            nxt = pk[ps[1] + 1]
            check(nxt[0] == "V" and groups_in(nxt, GB[fmt]) == groups_total, "%s: the frame after the new palette is whole (%d groups of %d)" % (fmt, groups_in(nxt, GB[fmt]), groups_total))
        # a window that is no nearer (scene A again): no new palette
        pk2 = wrun(fmt, {0: A[:6], 25: A[:6]})
        check(sum(p[0] == "P" for p in pk2) == 1, "%s: a window no nearer than the palette in use gives no new one" % fmt)
        # without a window, today's: one palette from the first frame
        pk3 = wrun(fmt, {})
        check(sum(p[0] == "P" for p in pk3) == 1, "%s: no window: the first frame's palette alone, as before" % fmt)
    if True:
        # the codebook (--vq) clears at the palette change: the frame is a Q with its clear bit
        pk = wrun("f8", {0: A[:6], 25: B[:6]}, vq=True)
        ps = [i for i, p in enumerate(pk) if p[0] == "P"]
        check(len(ps) == 2 and pk[ps[1] + 1][0] == "Q" and pk[ps[1] + 1][1] & 2, "f8 --vq: the frame after the new palette clears the book")
    # --gauge (videogate 1.12): after 40 frames a child codes them as groups and as 8 x 8 tiles; the answer comes as
    # a "G" packet before a later frame, once, with a verdict; not for mono
    import threading
    import time
    def moving(n):
        out = []
        for i in range(n):
            fr = np.zeros((136, 240, 3), np.uint8)
            fr[:] = (30, 60, 120)
            fr[:, :, 1] = (np.arange(240) * 1)[None, :] % 200 + 20
            y, x = 20 + (i * 3) % 90, 10 + (i * 5) % 200
            fr[y:y + 24, x:x + 24] = (250, 200, 40)
            out.append(fr)
        return out
    def grun(fmt, n, gap):
        pr = subprocess.Popen([AERAVID, fmt, "240", "136", "--gauge"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        got = []
        th = threading.Thread(target=lambda: got.append(pr.stdout.read()))
        th.start()
        for i, fr in enumerate(moving(n)):
            pr.stdin.write(b"F" + bytes([0]) + struct.pack(">HL", 8 * 16, i * 80) + fr.tobytes())
            pr.stdin.flush()
            if i >= 40:
                time.sleep(gap)
        pr.stdin.write(b"Q")
        pr.stdin.close()
        th.join()
        pr.wait()
        return packets(got[0])
    pk = grun("st4", 130, 0.1)
    gs = [p for p in pk if p[0] == "G"]
    txt = gs[0][2].decode() if gs else ""
    check(len(gs) == 1 and txt.split()[0] in ("tiles", "groups", "marginal", "unsure") and "B/frame" in txt,
          "--gauge: one G packet with a verdict (%s)" % txt[:60])
    check(gs and pk.index(gs[0]) > 40 and all(p[0] in "PVG" for p in pk), "--gauge: after the 40 frames, among the frames' packets")
    pk = grun("mono", 60, 0)
    check(not any(p[0] == "G" for p in pk), "--gauge: not for mono")
    # --tiles on (videogate 1.12): T frames; the picture they make as near the film as the groups'
    def moving_clip(n, w=240, h=136):
        out = []
        for i in range(n):
            fr = np.zeros((h, w, 3), np.uint8)
            fr[:] = (30, 60, 120)
            fr[:, :, 1] = (np.arange(w) * 1)[None, :] % 200 + 20
            fr[:, :, 0] = (np.arange(h) * 2)[:, None] % 180 + 30
            y, x = 20 + (i * 3) % (h - 40), 10 + (i * 5) % (w - 40)
            fr[y:y + 24, x:x + 24] = (250, 200, 40)
            out.append(fr)
        return np.array(out)
    def pal_of(pk):
        p = [x for x in pk if x[0] == "P"][0][2]
        first, n = struct.unpack(">HH", p[:4])
        return first, np.frombuffer(p[4:4 + 3 * n], np.uint8).reshape(n, 3)
    tclip = moving_clip(30)
    for fmt in ("st4", "f6", "f8"):
        pk = run(fmt, tclip, 8, tiles="on", clear=(20,))
        fr = [x for x in pk if x[0] in "VQT"]
        check(all(x[0] == "T" for x in fr) and len(fr) == 30 and fr[0][1] == 3,
              "%s --tiles on: T frames, the first whole with the book cleared (%s)" % (fmt, "".join(x[0] for x in fr)[:8]))
        check(fr[20][1] & 2 and not fr[21][1] & 2, "%s --tiles on: the book cleared where the head asked" % fmt)
        check(len(fr[20][2]) < len(fr[0][2]) / 2, "%s --tiles on: a cleared book is not a whole picture again (%d against %d bytes)" % (fmt, len(fr[20][2]), len(fr[0][2])))
        got = screen_t(pk, fmt, 240, 136)
        want = screen_t(run(fmt, tclip, 8), fmt, 240, 136)
        first, pal = pal_of(pk)
        pens = lambda scr: pixels(scr, "st4" if fmt == "st4" else "f8", 240, 136)
        if fmt == "f6":
            # (the screen's pens 192-255: planes 6 and 7 set, the pen number the six low planes' value + 192)
            full = lambda scr: np.frombuffer(scr, ">u2").reshape(136, 15, 8)
            def pen_of(scr):
                a = full(scr)
                bits = (a[..., :, None] >> np.arange(15, -1, -1)) & 1
                return sum(bits[:, :, q, :].astype(np.int32) << q for q in range(8)).reshape(136, 240) - 192
            ca, cb = pal[pen_of(got)], pal[pen_of(want)]
        elif fmt == "f8":
            full = lambda scr: np.frombuffer(scr, ">u2").reshape(136, 15, 8)
            def pen_of(scr):
                a = full(scr)
                bits = (a[..., :, None] >> np.arange(15, -1, -1)) & 1
                return sum(bits[:, :, q, :].astype(np.int32) << q for q in range(8)).reshape(136, 240) - first
            ca, cb = pal[pen_of(got)], pal[pen_of(want)]
        else:
            ca, cb = pal[pens(got)], pal[pens(want)]
        ea, eb = cell_err(ca, tclip[-1]), cell_err(cb, tclip[-1])
        check(ea <= eb + 4, "%s --tiles on: the last picture as near the film as the groups' (%.1f against %.1f)" % (fmt, ea, eb))
    pk = run("st4", tclip, 8, tiles="auto")
    check(all(x[0] == "V" for x in pk if x[0] in "VQT"), "st4 --tiles auto: no verdict yet, V frames")
    # --tiles auto: V frames until the gauge's verdict, then T (whole, the book cleared); a verdict of groups: back to V
    def auto_run(verdict, n=140):
        env = dict(os.environ, AERAVID_GAUGE_VERDICT=str(verdict))
        pr = subprocess.Popen([AERAVID, "st4", "240", "136", "--tiles", "auto"], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, env=env)
        got = []
        th = threading.Thread(target=lambda: got.append(pr.stdout.read()))
        th.start()
        for i, fr in enumerate(moving_clip(n)):
            pr.stdin.write(b"F" + bytes([0]) + struct.pack(">HL", 8 * 16, i * 80) + fr.tobytes())
            pr.stdin.flush()
            if i >= 40:
                time.sleep(0.05)
        pr.stdin.write(b"Q")
        pr.stdin.close()
        th.join()
        pr.wait()
        return packets(got[0])
    pk = auto_run(1)
    kinds = "".join(x[0] for x in pk if x[0] in "VT")
    ts = kinds.find("T")
    check(ts >= 40 and "V" not in kinds[ts:] and kinds[:ts] == "V" * ts,
          "st4 --tiles auto, the verdict tiles: V frames, then T from frame %d on" % ts)
    ft = [x for x in pk if x[0] == "T"]
    check(ft and ft[0][1] == 3, "the first T frame whole, the book cleared")
    got = screen_t(pk, "st4", 240, 136)
    first, pal = pal_of(pk)
    check(cell_err(pal[pixels(got, "st4", 240, 136)], moving_clip(140)[-1]) < 12, "the mixed stream's last picture is the film's")
    pk = auto_run(2, 90)
    check(not any(x[0] == "T" for x in pk), "st4 --tiles auto, the verdict groups: V frames throughout")
    pk = run("mono", tclip[:5], 0, tiles="on")
    check(all(x[0] == "V" for x in pk if x[0] in "VQT"), "mono --tiles on: not for mono, V frames")
    print("aeravid: %s" % ("all passed" if not failed else "%d FAILED" % failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
