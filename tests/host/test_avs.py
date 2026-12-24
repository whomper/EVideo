#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""src/avs.c, the Atari's reading of the Gateway's stream, on this computer
(test_avs, built with ASan): streams made by aeravid read to the same
picture as aeravid sent; damaged streams refused, never read past; a
thousand random damages survived.

    python3 tests/host/test_avs.py TEST_AVS AERAVID
"""
import os
import random
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "video"))
import test_aeravid as ta  # noqa: E402  (its frames' decoding: the reference)

TEST_AVS, AERAVID = sys.argv[1], sys.argv[2]
ta.AERAVID = AERAVID
CODE = {"mono": 1, "st2": 2, "st4": 4, "f6": 6, "f8": 8, "tc16": 16, "c8": 108}
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def pk(t, body, flags=0):
    if len(body) & 1:
        body += b"\0"
    return struct.pack(">BBHL", ord(t), flags, 0, len(body)) + body


def head(fmt, w, h, title=b"Test", version=1, sound=0, rate=0):
    return pk("H", struct.pack(">HHHHHHLLH", version, CODE[fmt], w, h, 1250, sound, rate, 2000, len(title)) + title)


def read(data):
    d = tempfile.mkdtemp()
    s, p = os.path.join(d, "s"), os.path.join(d, "p")
    open(s, "wb").write(data)
    r = subprocess.run([TEST_AVS, s, p], capture_output=True, timeout=60)
    pic = open(p, "rb").read() if os.path.exists(p) else b""
    return r.returncode, r.stdout.decode(), r.stderr.decode(), pic


def frames_of(fmt, clip):
    return b"".join(pk(t, body, fl) for t, fl, body in ta.run(fmt, clip, 0 if fmt == "mono" else 8))


def main():
    work = tempfile.mkdtemp()
    src = os.path.join(work, "clip.mkv")
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=320x200:rate=25:duration=1",
                    "-c:v", "ffv1", src], check=True)
    for fmt in ("mono", "st2", "st4", "f6", "f8", "tc16", "c8"):
        w, h = 160, 96
        clip = ta.videnc.frames(src, 0, 1, 12.5, w, h)
        body = frames_of(fmt, clip)
        data = head(fmt, w, h) + pk("W", b"\xff\xffFetching") + body + pk("E", b"\0\0The end")
        rc, out, err, pic = read(data)
        want = ta.screen(ta.packets(body), fmt, w, h)
        check(rc == 0 and pic == want and "end 0: The end" in out and "%d frames" % len(clip) in out,
              "%s: the stream read whole, the picture as aeravid sent it (%s)" % (fmt, out.strip().splitlines()[-1]))
    # the codebook's Q frames (decided 12 Dec 2026): read to the picture aeravid --vq sent (f6's groups as
    # the screen's 16: planes 6 and 7 set)
    for fmt in ("st4", "f6", "f8", "tc16"):
        w, h = 160, 96
        clip = ta.videnc.frames(src, 0, 1, 12.5, w, h)
        body = b"".join(pk(t, b, fl) for t, fl, b in ta.run(fmt, clip, 8, vq=True, clear=(6,)))
        rc, out, err, pic = read(head(fmt, w, h) + body + pk("E", b"\0\0The end"))
        want, _ = ta.screen_q(ta.packets(body), fmt, w, h)
        if fmt == "f6":
            want = b"".join(want[i:i + 12] + b"\xff" * 4 for i in range(0, len(want), 12))
        check(rc == 0 and pic == want and "%d frames" % len(clip) in out,
              "%s Q: the stream read whole, the picture as aeravid --vq sent it (%s)" % (fmt, (out or err).strip().splitlines()[-1]))
    # the tiles' T frames (decided 24 Dec 2026): read to the picture an independent decoder (the test's own) makes
    tclip = ta.videnc.frames(src, 0, 1, 12.5, 160, 96)
    for fmt in ("st4", "f6", "f8"):
        body = b"".join(pk(t, b, fl) for t, fl, b in ta.run(fmt, tclip, 8, tiles="on", clear=(6,)))
        rc, out, err, pic = read(head(fmt, 160, 96) + body + pk("E", b"\0\0The end"))
        want = ta.screen_t(ta.packets(body), fmt, 160, 96)
        check(rc == 0 and pic == want and "%d frames" % len(tclip) in out,
              "%s T: the stream read whole, the picture as the packet layout says (%s)" % (fmt, (out or err).strip().splitlines()[-1]))
    t1 = [(t, fl, b) for t, fl, b in ta.run("st4", tclip, 8, tiles="on")]
    tb = t1[1][2]
    hd = head("st4", 160, 96)
    rc, _, err, _ = read(hd + pk("T", tb[:-6], 0))
    check(rc == 1, "refused: a T frame cut short (%s)" % err.strip())
    rc, _, err, _ = read(hd + pk("T", tb + bytes(8), 0))
    check(rc == 1, "refused: a T frame longer than its masks (%s)" % err.strip())
    bad_t = struct.pack(">LH", 0, 1) + struct.pack(">H", 2048) + bytes(32)
    rc, _, err, _ = read(hd + pk("T", bad_t + bytes(4 * 20 * 2), 0))
    check(rc == 1, "refused: a T tile's place past the book (%s)" % err.strip())
    # a mask naming a tile row past the picture's last
    m = struct.pack(">LH", 0, 0) + b"".join(struct.pack(">L", 0) for _ in range(20))
    rc, _, err, _ = read(hd + pk("T", m, 0))
    check(rc == 1, "refused: a mask's bit past the picture's last row (%s)" % err.strip())
    clip = ta.videnc.frames(src, 0, 1, 12.5, 160, 96)
    good = head("st4", 160, 96) + frames_of("st4", clip)
    goodq = head("st4", 160, 96) + b"".join(pk(t, b, fl) for t, fl, b in ta.run("st4", clip, 8, vq=True))

    def bad(data, what):
        rc, out, err, _ = read(data)
        check(rc == 1, "refused: %s (%s)" % (what, err.strip()))

    bad(head("st4", 160, 96, version=2), "another version")
    bad(head("st4", 150, 96), "a width not a multiple of 16")
    bad(pk("H", struct.pack(">HHHHHHLLH", 1, 4, 160, 96, 1250, 0, 0, 0, 200) + b"x" * 10), "a title longer than its packet")
    bad(pk("H", struct.pack(">HHHHHHLLH", 1, 99, 160, 96, 1250, 0, 0, 0, 0)), "a format it doesn't know")
    bad(good[:-3], "the last packet cut short")
    bad(head("st4", 160, 96) + struct.pack(">BBHL", ord("V"), 0, 0, 7) + bytes(8), "an odd length")
    bad(head("st4", 160, 96) + struct.pack(">BBHL", ord("V"), 0, 0, 5 << 20) + bytes(8), "a length past the most")
    v = struct.pack(">LH", 0, 1) + struct.pack(">HH", 9, 2) + bytes(16)     # x 9 of 10, 2 groups: past the row
    bad(head("st4", 160, 96) + pk("V", v), "a run past its row's end")
    v = struct.pack(">LH", 0, 1) + struct.pack(">HH", 959, 1) + bytes(8)    # the last group: fine
    rc, out, err, _ = read(head("st4", 160, 96) + pk("V", v))
    check(rc == 0, "a run at the picture's last group taken")
    v = struct.pack(">LH", 0, 1) + struct.pack(">HH", 960, 1) + bytes(8)
    bad(head("st4", 160, 96) + pk("V", v), "a run after the picture")
    v = struct.pack(">LH", 0, 2) + struct.pack(">HH", 0, 1) + bytes(8)
    bad(head("st4", 160, 96) + pk("V", v), "more runs than the packet holds")
    v = struct.pack(">LH", 0, 1) + struct.pack(">HH", 0, 0)
    bad(head("st4", 160, 96) + pk("V", v), "a run of no groups")
    v = struct.pack(">LH", 0, 1) + struct.pack(">HH", 0, 1) + bytes(8) + bytes(4)
    bad(head("st4", 160, 96) + pk("V", v), "a frame longer than its runs")
    bad(head("st4", 160, 96) + pk("P", struct.pack(">HH", 250, 16) + bytes(48)), "a palette past pen 255")
    bad(head("st4", 160, 96) + pk("P", struct.pack(">HH", 0, 16) + bytes(10)), "a palette shorter than its count")
    q = struct.pack(">LH", 0, 1) + struct.pack(">HH", 0, 1) + struct.pack(">H", 4096)
    bad(head("st4", 160, 96) + pk("Q", q), "a Q group's number past the book")
    q = struct.pack(">LH", 0, 1) + struct.pack(">HH", 0, 1) + struct.pack(">H", 0x8000 | 4096) + bytes(8)
    bad(head("st4", 160, 96) + pk("Q", q), "a Q group's place past the book")
    q = struct.pack(">LH", 0, 1) + struct.pack(">HH", 0, 2) + struct.pack(">H", 0x8000) + bytes(8)
    bad(head("st4", 160, 96) + pk("Q", q), "a Q run longer than its packet")
    q = struct.pack(">LH", 0, 1) + struct.pack(">HH", 9, 2) + struct.pack(">HH", 0, 0)
    bad(head("st4", 160, 96) + pk("Q", q), "a Q run past its row's end")
    # the sound (the head's form and rate; 'A' packets of whole frames, their times going on)
    snd = pk("A", struct.pack(">L", 0) + bytes(1000)) + pk("A", struct.pack(">L", 40) + bytes(1000))
    rc, out, err, _ = read(head("st4", 160, 96, sound=4, rate=24585) + snd + frames_of("st4", clip[:2]))
    check(rc == 0 and "sound 4 at 24585: 2000 bytes" in out and "2 frames" in out,
          "a stream with sound (16-bit stereo, 24585 Hz) read: %s" % out.strip().splitlines()[-1])
    rc, out, err, _ = read(head("st4", 160, 96, sound=1, rate=12517) + pk("A", struct.pack(">L", 0) + bytes(501)))
    check(rc == 0 and "sound 1 at 12517: 502 bytes" in out, "8-bit mono: any even count of bytes")
    bad(head("st4", 160, 96, sound=3, rate=12517), "a sound form it doesn't know")
    bad(head("st4", 160, 96, sound=1, rate=1000), "a sound rate too low")
    bad(head("st4", 160, 96, sound=0, rate=12517), "a rate with no sound")
    bad(head("st4", 160, 96) + snd, "sound in a stream whose head has none")
    bad(head("st4", 160, 96, sound=4, rate=24585) + pk("A", struct.pack(">L", 0) + bytes(6)), "a sound frame cut (6 bytes of 4-byte frames)")
    bad(head("st4", 160, 96, sound=4, rate=24585) + pk("A", b"\0\0"), "a sound packet shorter than its time")
    bad(head("st4", 160, 96, sound=1, rate=12517) + pk("A", struct.pack(">L", 80) + bytes(2)) + pk("A", struct.pack(">L", 40) + bytes(2)),
        "the sound's time going back")
    # a packet type it doesn't know is skipped
    rc, out, err, _ = read(head("st4", 160, 96) + pk("Z", b"future") + frames_of("st4", clip[:2]))
    check(rc == 0 and "2 frames" in out, "a packet type it doesn't know skipped")
    # random damage: refused or read, never past the buffer (ASan would stop it)
    rnd = random.Random(7)
    crashed = 0
    for i in range(400):
        d = bytearray(good)
        for _ in range(rnd.randint(1, 8)):
            d[rnd.randrange(len(d))] = rnd.randrange(256)
        if rnd.random() < 0.3:
            d = d[:rnd.randrange(len(d))]
        rc, out, err, _ = read(bytes(d))
        crashed += rc not in (0, 1)
    check(crashed == 0, "400 randomly damaged streams: each read or refused, none crashed (%d did)" % crashed)
    crashed = 0
    for i in range(400):
        d = bytearray(goodq)
        for _ in range(rnd.randint(1, 8)):
            d[rnd.randrange(len(d))] = rnd.randrange(256)
        if rnd.random() < 0.3:
            d = d[:rnd.randrange(len(d))]
        rc, out, err, _ = read(bytes(d))
        crashed += rc not in (0, 1)
    check(crashed == 0, "400 randomly damaged Q streams: each read or refused, none crashed (%d did)" % crashed)
    print("avs: %s" % ("all passed" if not failed else "%d FAILED" % failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
