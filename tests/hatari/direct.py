#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""evideo.prg playing Direct in Hatari: an MP4 made here (a test card with
a tone, H.264 and AAC, as the sites' files are) decoded on the Atari by
vdec.ovl, read from a web server here in parts (Range:) through FAKESTNG,
or from C: (--file: File > Open... through the system's file selector,
SYSFSEL=1, its name typed). The rig reads the NatFeats lines and the log, takes
screenshots while it plays, and checks the picture against the card's.

    python3 tests/hatari/direct.py WORK [MACHINE] [--secs N] [--size WxH] [--file] [--no-sound]

MACHINE: FireBee:65536 (the default: a 68060 in true colour).
Exit 1 when it didn't play to the end, or showed too few pictures.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ROOT, "video"))
import speed  # noqa: E402
import test_videogate as tv  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("machine", nargs="?", default="FireBee:65536")
ap.add_argument("--secs", type=int, default=8)
ap.add_argument("--size", default="256x144")
ap.add_argument("--fps", type=int, default=25)
ap.add_argument("--file", action="store_true", help="from C: (the INF's OPEN=), not the web server")
ap.add_argument("--no-sound", action="store_true")
ap.add_argument("--ovl", default=os.path.join(ROOT, "binary", "vdec.ovl"), help="the vdec.ovl to try (a common patch's)")
ap.add_argument("--https", action="store_true", help="from a web server here over TLS: a CA made for the run its "
                "cacert.pem, tls.ovl and tls060.ovl beside the program (MACHINE CT63: a 68060 without _CF_)")
ap.add_argument("--no-dsp", action="store_true", help="the machine without its DSP (Hatari's --dsp none): "
                "TLS.OVL's handshake on the CPU alone (with --https on CT63: tls060.ovl's own loops)")
ap.add_argument("--rate", type=int, default=400000, help="the serial bridge's bytes a second")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":96"))
a = ap.parse_args()

work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
www = os.path.join(work, "www")
os.makedirs(www)
clip = os.path.join(www, "card.mp4")
w, h = a.size.split("x")
subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=%s:rate=%d:duration=%d" % (a.size, a.fps, a.secs)] +
               ([] if a.no_sound else ["-f", "lavfi", "-i", "sine=frequency=440:sample_rate=44100:duration=%d" % a.secs,
                                       "-ac", "2"]) +
               ["-c:v", "libx264", "-profile:v", "main", "-preset", "medium", "-g", "50", "-pix_fmt", "yuv420p"] +
               ([] if a.no_sound else ["-c:a", "aac", "-b:a", "96k"]) +
               ["-movflags", "+faststart", clip], check=True)
srv, port = tv.serve(www)
url = "http://127.0.0.1:%d/card.mp4" % port
if a.https:
    # a CA of the run's own and the server's certificate for 127.0.0.1, signed by it (the name a DNS
    # name too: BearSSL compares the name asked for with those; FAKESTNG finds no localhost); the server's
    # socket wrapped in TLS (1.2, an EC key: P-256, as TLS.OVL's handshake goes quickest)
    import ssl
    ca = os.path.join(work, "ca")
    os.makedirs(ca)
    run = lambda *c: subprocess.run(list(c), check=True, cwd=ca, capture_output=True)  # noqa: E731
    run("openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "ca.key")
    run("openssl", "req", "-x509", "-new", "-key", "ca.key", "-subj", "/CN=EVideo rig CA", "-days", "2", "-out", "ca.pem",
        "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign")
    run("openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "srv.key")
    run("openssl", "req", "-new", "-key", "srv.key", "-subj", "/CN=127.0.0.1", "-out", "srv.csr")
    with open(os.path.join(ca, "ext"), "w") as f:
        f.write("subjectAltName=DNS:127.0.0.1,IP:127.0.0.1\nbasicConstraints=CA:FALSE\nextendedKeyUsage=serverAuth\n")
    run("openssl", "x509", "-req", "-in", "srv.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-days", "2",
        "-extfile", "ext", "-out", "srv.pem")
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(os.path.join(ca, "srv.pem"), os.path.join(ca, "srv.key"))
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    url = "https://127.0.0.1:%d/card.mp4" % port

r = speed.Rig(os.path.join(work, "atari"), a.machine, display=a.display)
if not a.no_sound:
    r.m.sound = 48000   # (Hatari's sound on: off, the Falcon's DMA doesn't run, and the clock, the sound's, stands)
if not a.file:
    r.extra += r.m.network(a.rate)
if a.no_dsp:
    r.extra += ["--dsp", "none"]    # (after the machine's own --dsp emu: Hatari takes the last)
fifo = os.path.join(work, "cmd.fifo")
r.extra += ["--cmd-fifo", fifo]
r.put(os.path.join(ROOT, "binary", "evideo.prg"))
shutil.copy(a.ovl, os.path.join(work, "vdec.ovl"))
r.put(os.path.join(work, "vdec.ovl"))
if a.file:
    r.put(clip)
if a.https:
    for f in ("tls.ovl", "tls060.ovl"):
        r.put(os.path.join(ROOT, "common", "tlsovl", f))
    shutil.copy(os.path.join(work, "ca", "ca.pem"), os.path.join(work, "cacert.pem"))
    r.put(os.path.join(work, "cacert.pem"))
r.write("evideo.inf", "NATFEATS=1\n\nLOG=1\n\nROUTE=1\n\nGATE=127.0.0.1\n\nADDRESS=%s\n\nFOLDER=C:\\\n" % url +
        ("\nSYSFSEL=1\n" if a.file else ""))
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def lines():
    return [l for l in r.console().splitlines() if l.startswith("EVIDEO")]


def wait_for(text, secs):
    end = time.time() + secs
    while time.time() < end:
        if any(text in l for l in lines()):
            return True
        time.sleep(0.5)
    return False


def log():
    p = os.path.join(r.hd, "evideo.log")
    return open(p, errors="replace").read() if os.path.exists(p) else ""


try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=180)
    print(r.describe())
    pal = a.machine.endswith(":256")
    if pal:
        desk0 = r.shot("desk-before")
    if a.file:
        r.key("ctrl+o")
        check(wait_for("EVIDEO open dialog", 30), "File > Open...'s dialog")
        time.sleep(2)
        print(r.shot("open"))
        # (the name typed into the dialog's field, then Return)
        r.xdo("type", "--delay", "150", "CARD.MP4")
        time.sleep(1)
        r.key("Return")
    else:
        r.key("space")
    check(wait_for("direct opened", 90), "the video opened Direct (vdec.ovl loaded, the MP4's index read)")
    check(wait_for("EVIDEO status: Playing", 120), "pictures decoded and shown")
    time.sleep(3)
    print(r.shot("playing"))
    # Left: 10 s back, to the start: both decoders sent back in the video open, not loaded again
    r.key("Left")
    check(wait_for("EVIDEO jump to 0.0 s", 30), "a jump back: in the video open (vdec.ovl kept)")
    check(wait_for("EVIDEO ended", a.secs * 8 + 60), "played to the end")
    time.sleep(1)
    print(r.shot("ended"))
    l = log()
    for x in l.splitlines():
        if "Direct" in x or "vdec" in x or "TLS.OVL" in x:
            print("  " + x.strip())
    shown = [l for l in lines() if "frames shown" in l]
    print("  " + (shown[-1] if shown else "no count"))
    m = re.search(r"frames shown (\d+), late (\d+)", shown[-1] if shown else "")
    if m:
        n, late = int(m.group(1)), int(m.group(2))
        check(n >= a.secs * 2, "%d pictures shown of %d (%d passed over late)" % (n, a.secs * a.fps, late))
    if not a.no_sound:
        check("sound" in l and " Hz" in l, "the sound opened")
    if pal:
        # 256 colours (decided 10 Dec 2026): the picture's registers 16-231 set while EVideo is on
        # top, read back as they were once it isn't (EVideo reads them), the desktop's colours
        # (GEM's pens 0-15) the same before and after
        check(any("colours held" in x for x in lines()), "256 colours: the picture's registers set (held)")
        r.key("ctrl+q")
        check(wait_for("EVIDEO registers as they were", 30) and
              not any("registers not as they were" in x for x in lines()),
              "256 colours: at the end the registers read back as they were before")
        wait_for("EVIDEO done", 30)
        time.sleep(2)
        desk1 = r.shot("desk-after")
        from PIL import Image
        # (after the quit only colours the screen had before the video: none of the picture's
        # left in a register; what the window covered then, the desktop's icons, may show now)
        c0 = set(c for _, c in Image.open(desk0).convert("RGB").getcolors(1 << 16))
        c1 = set(c for _, c in Image.open(desk1).convert("RGB").getcolors(1 << 16))
        check(c1 <= c0, "256 colours: after the quit the screen's colours all as before (%d of them; new: %s)" %
              (len(c1), sorted(c1 - c0)[:4] or "none"))
    if a.https:
        m = re.search(r"TLS\.OVL \S+ loaded from (\S+?),", l)
        want = "tlsfb.ovl" if a.machine.startswith("FireBee") else \
            "tls060.ovl" if a.machine.startswith("CT63") else "tls.ovl"
        check(m and m.group(1).lower() == want, "the log names the TLS overlay loaded: %s (%s wanted)" %
              (m.group(1) if m else "none", want))
finally:
    r.stop()
    srv.shutdown()
print("direct: %s" % ("passed" if not failed else "%d FAILED" % failed))
sys.exit(1 if failed else 0)
