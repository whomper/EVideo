#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""evideo.prg playing through the Gateway on the owner's kind of network: real
STinG 1.26 with AERANEC on an EtherNEC (the NetUSBee's chip) in common's
patched Hatari, over a TAP interface to this computer (common/net/enec,
root). videogate listens on the TAP's address (wire.py's PI) and the Atari
is wire.py's ATARI; the reference rig for EVideo's UDP (docs/UDP.md: its
rate and loss), FAKESTNG's rigs (play.py) the rest.

    sudo python3 tests/hatari/enec.py WORK [--machine Falcon-4:256] --sting DIR --hatari HATARI
                                      [--secs 8] [--inf KEY=V;KEY=V] [--drop N] [--rcv-wnd 4380]

DIR: STinG 1.26's release unpacked (AUTO\\STING.PRG, STING\\TCP.STX, UDP.STX:
common/tests/netbench/getsting.sh); HATARI: common/net/enec/hatari/build.sh's.
--drop N loses every Nth frame each way (wire.py's NETDROP). The run prints
the stream's way (UDP or TCP), the Gateway's line, and EVideo's 10 s lines.
Exit 1 when it didn't play to the end.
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
ENEC = os.path.join(ROOT, "common", "net", "enec")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ENEC, "hatari"))
sys.path.insert(0, os.path.join(ENEC, "test"))
import speed  # noqa: E402
import card  # noqa: E402
import run as enecrun  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("--machine", default="Falcon-4:256")
ap.add_argument("--sting", required=True)
ap.add_argument("--hatari", required=True)
ap.add_argument("--secs", type=int, default=8)
ap.add_argument("--inf", default="")
ap.add_argument("--clip", default=None, help="a film instead of the test card (build/clips/zoom.mp4: the camera moving "
                "the whole time, a stream that needs more than the link may take)")
ap.add_argument("--start", type=float, default=0)
ap.add_argument("--drop", type=int, default=0)
ap.add_argument("--rcv-wnd", default="4380", help="STinG's receive window (the advised 4380)")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":97"))
ap.add_argument("--prg", default=os.path.join(ROOT, "binary", "evideo.prg"),
                help="the program (the profiled build for --aesgap)")
ap.add_argument("--aesgap", action="store_true", help="the profiled build's longest stretches on the real stack: "
                "playing, Pause, Play again and Settings over the video (the speed rig's rows, FAKESTNG's left out)")
a = ap.parse_args()
if a.drop:
    os.environ["NETDROP"] = str(a.drop)
import wire  # noqa: E402  (NETDROP read at its import)

work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
subprocess.run(["make", "-s", "-C", ENEC], check=True)                          # AERANEC.STX
subprocess.run(["make", "-s", "-C", os.path.join(HERE, "enec")], check=True)    # SETIP.PRG
stats = wire.start(lambda m: None)
time.sleep(0.5)

# the test card and the stand-in yt-dlp as play.py's, videogate on the TAP's address
g, page, srv = (card.gateway(work, a.secs, src=a.clip, start=a.start, title="Busy film") if a.clip
                else card.gateway(work, a.secs))
g.stop()
gw = os.path.join(work, "gate")
port = card.tv.free_port()
gate = subprocess.Popen([sys.executable, os.path.join(ROOT, "video", "videogate.py"), "--bind", wire.PI, "--port",
                         str(port), "--allow", wire.ATARI, "--allow-local", "--yt-dlp", os.path.join(gw, "yt-dlp"),
                         "--aeravid", card.tv.AERAVID], stderr=open(os.path.join(gw, "gate.log"), "a"))

r = speed.Rig(os.path.join(work, "atari"), a.machine, display=a.display)
# a floppy, as common/net/enec's rigs boot (the EtherNEC takes the cartridge port, where Hatari's GEMDOS
# drive would be): AUTO\STING.PRG, then ZSETIP.PRG (the port's address, as the CPX sets it), STING\ with
# its modules and settings (DEFAULT.CFG as those rigs', the receive window as asked), EVIDEO.PRG started
# by the desktop (NEWDESK.INF's #Z) with its INF beside it
flop = os.path.join(work, "flop")
for d in ("AUTO", "STING"):
    os.makedirs(os.path.join(flop, d))
shutil.copy(os.path.join(a.sting, "AUTO", "STING.PRG"), os.path.join(flop, "AUTO", "STING.PRG"))
with open(os.path.join(flop, "AUTO", "STING.INF"), "w") as f:
    f.write("A:\\STING\\\r\n")
shutil.copy(os.path.join(ROOT, "build", "enec", "SETIP.PRG"), os.path.join(flop, "AUTO", "ZSETIP.PRG"))
for x in ("TCP.STX", "UDP.STX"):
    shutil.copy(os.path.join(a.sting, "STING", x), os.path.join(flop, "STING", x))
shutil.copy(os.path.join(ENEC, "build", "AERANEC.STX"), os.path.join(flop, "STING", "AERANEC.STX"))
cfg = "\n".join(("RCV_WND     = %s" % a.rcv_wnd) if l.startswith("RCV_WND") else l for l in enecrun.CFG.split("\n"))
with open(os.path.join(flop, "STING", "DEFAULT.CFG"), "w") as f:
    f.write(cfg.replace("\n", "\r\n"))
with open(os.path.join(flop, "STING", "ROUTE.TAB"), "w") as f:
    f.write("0.0.0.0\t\t0.0.0.0\t\tEtherNet\t0.0.0.0\r\n")
shutil.copy(a.prg, os.path.join(flop, "EVIDEO.PRG"))
with open(os.path.join(flop, "EVIDEO.INF"), "w") as f:
    f.write("NATFEATS=1\r\n\r\nNFLOG=1\r\n\r\n" + ("" if "LOG=0" in a.inf else "LOG=1\r\n\r\n") + "GATE=%s\r\n\r\nGATEPORT=%d\r\n\r\nADDRESS=%s\r\n\r\nSIZE=%d\r\n\r\nFPS=3\r\n" %
            (wire.PI, port, page, 3 if r.m.screen == "mono" else 2) +
            "".join("\r\n%s\r\n" % kv for kv in a.inf.split(";") if kv))
mode = speed.machines.FALCON_MODE.get(r.m.screen, 0x1B)
with open(os.path.join(flop, "NEWDESK.INF"), "w", newline="") as f:
    f.write(speed.machines.NEWDESK % (mode >> 8, mode & 0xFF) + "#Z 01 A:\\EVIDEO.PRG@ \r\n")
img = os.path.join(work, "boot.st")
subprocess.run(["mkfs.fat", "-C", "-F", "12", "-f", "2", "-r", "112", "-s", "2", "-S", "512", img, "720"], check=True,
               capture_output=True)
menv = dict(os.environ, MTOOLS_SKIP_CHECK="1")
subprocess.run(["mmd", "-i", img, "::AUTO", "::STING"], check=True, env=menv)
for rel in ("AUTO/STING.PRG", "AUTO/STING.INF", "AUTO/ZSETIP.PRG", "STING/TCP.STX", "STING/UDP.STX", "STING/AERANEC.STX",
            "STING/DEFAULT.CFG", "STING/ROUTE.TAB", "EVIDEO.PRG", "EVIDEO.INF", "NEWDESK.INF"):
    subprocess.run(["mcopy", "-i", img, os.path.join(flop, rel), "::" + rel], check=True, env=menv)
margs = [x for x in r.m.args()]
for opt in ("--harddrive", "--gemdos-drive"):
    if opt in margs:
        i = margs.index(opt)
        del margs[i:i + 2]
r.m.args = lambda: margs
fifo = os.path.join(work, "cmd.fifo")
r.extra += ["--disk-a", img, "--cmd-fifo", fifo]
# the patched Hatari (its EtherNEC on the cartridge port, HATARI_ENEC) as the rig's "hatari"
bindir = os.path.join(work, "bin")
os.makedirs(bindir)
os.symlink(os.path.abspath(a.hatari), os.path.join(bindir, "hatari"))
os.environ["PATH"] = bindir + os.pathsep + os.environ["PATH"]
os.environ["HATARI_ENEC"] = "%d,%d" % (wire.HATARI_PORT, wire.OUR_PORT)
ok = False
try:
    try:
        r.start(None, ready="EVIDEO ready", boot=300)
    except RuntimeError:
        print("the start failed: " + r.shot("start-failed"))
        raise
    r.key("space")
    gaps = []
    if a.aesgap:
        def stretch(what, do, secs):
            """the longest AESGAP from just before do() for secs"""
            mark = len(r.console())
            do()
            time.sleep(secs)
            g = [int(x) for x in re.findall(r"AESGAP (\d+) ms", r.console()[mark:])]
            gaps.append((what, max(g) if g else 0))

        def until(text, secs):
            t = time.time() + secs
            while time.time() < t and not any(text in l for l in r.console().splitlines()):
                time.sleep(0.5)
        until("EVIDEO status: Playing", 120)
        time.sleep(5)
        stretch("Playing (its turns)", lambda: None, 6)
        stretch("Pause (Space)", lambda: r.key("space"), 2)
        stretch("Play again (Space), and its turns", lambda: r.key("space"), 4)
        stretch("Settings over the playing video", lambda: r.key("ctrl+comma"), 3)
        with open(fifo, "w") as f:
            f.write("hatari-event keypress 0x61\n")     # (Undo: Settings closed)
        time.sleep(2)
    t_end = time.time() + a.secs * 8 + 90
    while time.time() < t_end:
        time.sleep(2)
        if any("frames shown" in l for l in r.console().splitlines() if l.startswith("EVIDEO")):
            ok = True
            break
    # EVideo quits (its log closed), then Hatari, so that the floppy, the log on it, is written back
    r.key("ctrl+q")
    time.sleep(5)
    with open(fifo, "w") as f:
        f.write("hatari-shortcut quit\n")
    try:
        r.hatari.wait(30)
    except subprocess.TimeoutExpired:
        pass
finally:
    r.stop()
    gate.terminate()
    srv.shutdown()
subprocess.run(["mcopy", "-n", "-i", img, "::EVIDEO.LOG", os.path.join(work, "evideo.log")], env=menv, capture_output=True)
text = open(os.path.join(work, "evideo.log"), errors="replace").read() if os.path.exists(os.path.join(work, "evideo.log")) else ""
if not text:
    # (LOG=0: the lines came on the console, "EVLOG ..."; as the log's, after its 13-character time)
    text = "\n".join("00:00:00.00 EVideo -- " + l[6:] for l in open(r.log, errors="replace").read().splitlines()
                      if l.startswith("EVLOG "))
glog = open(os.path.join(gw, "gate.log")).read().strip().splitlines()
way = "UDP" if "UDP: the stream by UDP" in text else "TCP"
if way == "UDP" and "on over TCP from byte" in text:
    way = "UDP, then TCP"
print("EtherNEC rig, %s, STinG 1.26 + AERANEC, receive window %s%s: the stream by %s" %
      (a.machine, a.rcv_wnd, ", every %dth frame lost" % a.drop if a.drop else "", way))
for l in text.splitlines():
    if "10 s" in l or "frames shown" in l or "UDP:" in l:
        print("  " + l[13:])
for l in glog[-3:]:
    print("  gateway: " + l)
for what, ms in gaps:
    print("  AESGAP %-40s %s" % (what, "%d ms" % ms if ms else "<20 ms"))
print("enec: %s" % ("played to the end" if ok else "DID NOT PLAY TO THE END"))
sys.exit(0 if ok else 1)
