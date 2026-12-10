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


def run(fmt, clip, thresh, pal=None, fps=12.5):
    n, h, w, _ = clip.shape
    args = [AERAVID, fmt, str(w), str(h)]
    tmp = None
    if pal is not None:
        tmp = tempfile.NamedTemporaryFile(delete=False)
        tmp.write(pal.astype(np.uint8).tobytes())
        tmp.close()
        args += ["--pal", tmp.name]
    feed = b""
    for i, fr in enumerate(clip):
        feed += b"F\0" + struct.pack(">HL", int(round(thresh * 16)), int(i * 1000 / fps)) + fr.tobytes()
    feed += b"Q"
    r = subprocess.run(args, input=feed, stdout=subprocess.PIPE, check=True)
    if tmp:
        os.unlink(tmp.name)
    return packets(r.stdout)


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
    # a frame left out costs nothing: the next carries the change, and the screen ends the same
    clip = videnc.frames(src, 0, 2, 12.5, 160, 96)
    pal, lut = videnc.palette_for(clip, "st4")
    full = screen(run("st4", clip, 0, pal), "st4", 160, 96)
    some = screen(run("st4", np.concatenate([clip[:-1:3], clip[-1:]]), 0, pal), "st4", 160, 96)
    check(full == some, "frames left out: the last screen the same as with every frame")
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
    print("aeravid: %s" % ("all passed" if not failed else "%d FAILED" % failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
