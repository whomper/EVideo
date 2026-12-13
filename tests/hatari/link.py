#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The owner's conditions (decided 13 Dec 2026): a busy film at 240x144 in 256
colours, 12.5 frames a second, with sound, through the real videogate and
FAKESTNG, the serial bridge held to a home link's rate. What it measures is
what a user sees: the frames shown each second, the holds for the network
(how many, how long) and the frames the Gateway left out.

    python3 tests/hatari/link.py WORK [--rate 45000] [--secs 40] [--clip FILE]
                                      [--machine Falcon-4:256] [--inf KEY=V;...]

CLIP: a film of the corpus (tools/clips.sh fetches them into build/clips;
build/clips/zoom.mp4 by default: the camera moving the whole time). The
stream goes over TCP (UDP=0: the serial stand-in carries UDP at its line's
limit; the UDP way's rate is the EtherNEC rig's). Exit 1 when it didn't
play to the end.
"""
import argparse
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import speed  # noqa: E402
import card  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("--rate", type=int, default=45000, help="the serial bridge's bytes a second (the link)")
ap.add_argument("--secs", type=int, default=40)
ap.add_argument("--clip", default=os.path.join(ROOT, "build", "clips", "zoom.mp4"))
ap.add_argument("--start", type=float, default=0)
ap.add_argument("--machine", default="Falcon-4:256")
ap.add_argument("--inf", default="", help="more INF lines (SIZE=2;FPS=3 the default: 240x144, 12.5 a second)")
ap.add_argument("--prg", default=os.path.join(ROOT, "binary", "evideo.prg"))
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":95"))
a = ap.parse_args()

work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
if not os.path.exists(a.clip):
    sys.exit("link.py: no %s (tools/clips.sh fetches the corpus)" % a.clip)
gate, page, srv = card.gateway(work, a.secs, src=a.clip, start=a.start, title="Busy film")
gw = os.path.join(work, "gate")
r = speed.Rig(os.path.join(work, "atari"), a.machine, display=a.display)
r.extra += r.m.network(a.rate)
r.put(a.prg)
keys = dict(kv.split("=", 1) for kv in a.inf.split(";") if "=" in kv)
inf = {"NATFEATS": "1", "LOG": "1", "GATE": "127.0.0.1", "GATEPORT": str(gate.port), "ADDRESS": page,
       "SIZE": "2", "FPS": "3", "UDP": "0"}
inf.update(keys)
r.write("evideo.inf", "".join("%s=%s\n\n" % kv for kv in inf.items()))
ok = False
try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=180)
    r.key("space")
    end = time.time() + a.secs * 6 + 120
    while time.time() < end:
        time.sleep(2)
        if any("frames shown" in l for l in r.console().splitlines() if l.startswith("EVIDEO")):
            ok = True
            break
    r.key("ctrl+q")
    time.sleep(6)
finally:
    r.stop()
    gate.stop()
    srv.shutdown()
logs = [n for n in os.listdir(r.hd) if n.lower() == "evideo.log"]
text = open(os.path.join(r.hd, logs[0]), errors="replace").read() if logs else ""
holds = [int(m) for m in re.findall(r"the video on after (\d+) ms", text)]
tens = re.findall(r"10 s: (\d+) KB/s, reads \d+ ms apart at most; (\d+)\.(\d) frames a second, (\d+) late", text)
glog = open(os.path.join(gw, "gate.log")).read().strip().splitlines()
gl = [l for l in glog if "watched a video" in l]
m = re.search(r"(\d+) frames of (\d+)(?:; (\d+) left out late)?", gl[-1]) if gl else None
print("link rig: %s, %s, the link %d B/s, %d s of %s" % (a.machine, " ".join("%s=%s" % kv for kv in keys.items()) or
                                                       "240x144 12.5 a second", a.rate, a.secs, os.path.basename(a.clip)))
for kb, f, f10, late in tens:
    print("  10 s: %s KB/s, %s.%s frames a second, %s late" % (kb, f, f10, late))
fps = [int(f) + int(f10) / 10 for _, f, f10, _ in tens]
print("  frames a second: %.1f on average (%s)" % (sum(fps) / len(fps) if fps else 0, ", ".join("%.1f" % x for x in fps)))
print("  holds for the network: %d, %.1f s in all" % (len(holds), sum(holds) / 1000.0))
if m:
    print("  the Gateway: %s frames shown of %s, %s left out late" % (m.group(1), m.group(2), m.group(3) or 0))
for l in gl[-1:]:
    print("  gateway: " + l)
print("link: %s" % ("played to the end" if ok else "DID NOT PLAY TO THE END"))
sys.exit(0 if ok else 1)
