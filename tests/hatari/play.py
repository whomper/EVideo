#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EVIDEO.PRG playing through the Gateway, in Hatari: videogate runs here
with real ffmpeg and aeravid and a stand-in yt-dlp (video/test_videogate.py's),
the video a test card made here; the Atari reaches it through FAKESTNG and
its serial bridge (common/tools/machines.py's network). EVideo starts with
the video's address in its INF and plays it at Space; the rig reads its
NatFeats lines and takes screenshots while it plays and after the end.

    python3 tests/hatari/play.py WORK MACHINE [--rate BYTES_A_SECOND] [--secs N] [--shots]

MACHINE as machines.py names it (ST:mono, Falcon-4:256, Falcon-4:16, TT:ttmed ...).
Exit 1 when it didn't play to the end, or a frame was refused.
"""
import argparse
import json
import os
import shutil
import stat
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
ap.add_argument("machine")
ap.add_argument("--rate", type=int, default=120000, help="the serial bridge's bytes a second")
ap.add_argument("--secs", type=int, default=8, help="the test card's length")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":95"))
ap.add_argument("--keep", action="store_true", help="the work folder left for a look")
a = ap.parse_args()

work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
gw = os.path.join(work, "gate")
www = os.path.join(gw, "www")
os.makedirs(www)
clip = os.path.join(www, "card.mkv")
subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                "testsrc2=size=640x360:rate=25:duration=%d" % a.secs, "-c:v", "ffv1", clip], check=True)
srv, wport = tv.serve(www)
page = "http://127.0.0.1:%d/watch?v=card" % wport
known = {page: {"title": "Test card", "channel": "AERA", "duration": a.secs, "width": 640, "height": 360,
                "fps": 25, "is_live": False, "url": "http://127.0.0.1:%d/card.mkv" % wport}}
with open(os.path.join(gw, "known.json"), "w") as f:
    json.dump(known, f)
yt = os.path.join(gw, "yt-dlp")
with open(yt, "w") as f:
    f.write(tv.STANDIN % os.path.join(gw, "known.json"))
os.chmod(yt, os.stat(yt).st_mode | stat.S_IEXEC)
aeravid = os.path.join(ROOT, "build", "host", "aeravid")
subprocess.run(["make", "-s", "-C", ROOT, "build/host/aeravid"], check=True)
tv.AERAVID = aeravid
gate = tv.Gate(gw, ["--allow-local"])

r = speed.Rig(os.path.join(work, "atari"), a.machine, display=a.display)
r.extra += r.m.network(a.rate)
r.put(os.path.join(ROOT, "binary", "EVIDEO.PRG"))
r.write("EVIDEO.INF", "NATFEATS=1\n\nGATE=127.0.0.1\n\nGATEPORT=%d\n\nADDRESS=%s\n" % (gate.port, page))
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def lines():
    return [l for l in r.console().splitlines() if l.startswith("EVIDEO")]


def away():
    """the pointer to the screen's bottom right corner (not the menu bar: TOS drops a menu under it)"""
    g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
    r.xdo("mousemove", str(int(g["X"]) + int(g["WIDTH"]) - 3), str(int(g["Y"]) + int(g["HEIGHT"]) - 3))


def wait_for(text, secs):
    end = time.time() + secs
    while time.time() < end:
        if any(text in l for l in lines()):
            return True
        time.sleep(0.5)
    return False


try:
    r.start("C:\\EVIDEO.PRG", ready="EVIDEO ready", boot=180)
    desc = r.describe()
    r.key("space")
    check(wait_for("request sent", 60), "the request went to the Gateway")
    check(wait_for("EVIDEO status: Playing", 120), "frames came and play")
    time.sleep(2)
    away()
    print(r.shot("playing"))
    ended = wait_for("EVIDEO ended", a.secs * 6 + 60)
    check(ended, "it played to the end")
    time.sleep(2)
    print(r.shot("ended"))
    st = [l for l in lines() if l.startswith("EVIDEO status")]
    check(not any("damaged" in l or "doesn't" in l for l in lines()), "no frame refused, no error")
    print("  " + " | ".join(st[-4:]))
    r.key("ctrl+q")
    check(wait_for("EVIDEO done", 30), "quit")
finally:
    r.stop()
    gate.stop()
    srv.shutdown()
glog = open(os.path.join(gw, "gate.log")).read().strip().splitlines()
print("  gateway: " + (glog[-1] if glog else "-"))
print("play on %s: %s" % (desc if 'desc' in dir() else a.machine, "all passed" if not failed else "%d FAILED" % failed))
sys.exit(1 if failed else 0)
