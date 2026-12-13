#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""evideo.prg playing through the Gateway over MiNTnet on a network card:
FreeMiNT and XaAES in ARAnyM, inet4.xdd and nfeth.xif (common's
aranym/run.py --inet, a tap on this computer, root). videogate listens here
and the Atari is run.py's ATARI_IP; the stream's way (UDP, or TCP with
UDP=0) and its end are checked (docs/UDP.md: MiNTnet's UDP path, as the
EtherNEC rig is STinG's).

    sudo python3 tests/hatari/mintnet.py WORK [--secs 12] [--inf KEY=V;KEY=V]

Exit 1 when it didn't play to the end by the way it should.
"""
import argparse
import importlib.util
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import card  # noqa: E402

spec = importlib.util.spec_from_file_location("aranym_run", os.path.join(ROOT, "common", "tests", "aranym", "run.py"))
ara = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ara)

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("--secs", type=int, default=12)
ap.add_argument("--inf", default="")
ap.add_argument("--prg", default=os.path.join(ROOT, "binary", "evideo.prg"))
a = ap.parse_args()

work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
# the test card and the stand-in yt-dlp as play.py's; videogate on all of this computer's addresses (the tap's
# comes with the run), the Atari's alone let in
g, page, srv = card.gateway(work, a.secs)
g.stop()
gw = os.path.join(work, "gate")
port = card.tv.free_port()
gate = subprocess.Popen([sys.executable, os.path.join(ROOT, "video", "videogate.py"), "--bind", "0.0.0.0", "--port",
                         str(port), "--allow", ara.ATARI_IP, "--allow-local", "--yt-dlp", os.path.join(gw, "yt-dlp"),
                         "--aeravid", card.tv.AERAVID], stderr=open(os.path.join(gw, "gate.log"), "a"))
# (the card's page is on this computer's loopback: videogate fetches it there, not the Atari)
inf = os.path.join(work, "evideo.inf")
with open(inf, "w", newline="") as f:
    f.write("NATFEATS=1\r\n\r\nLOG=1\r\n\r\nGATE=%s\r\n\r\nGATEPORT=%d\r\n\r\nADDRESS=%s\r\n\r\nSIZE=2\r\n\r\nFPS=3\r\n" %
            (ara.HOST_IP, port, page) + "".join("\r\n%s\r\n" % kv for kv in a.inf.split(";") if kv))
try:
    rc = ara.main([os.path.join(work, "ara"), a.prg, "--inet", "--copy", inf, "--wait", "10", "--steps",
                   "until EVIDEO ready 240; wait 3; key space; until frames shown %d; wait 2; ctrl q; wait 6"
                   % (a.secs * 8 + 90), "--expect", "frames shown"])
finally:
    gate.terminate()
    srv.shutdown()
out = os.path.join(work, "ara", "out")
logs = [os.path.join(d, n) for d, _, ns in os.walk(out) for n in ns if n.lower() == "evideo.log"]
text = open(logs[0], errors="replace").read() if logs else ""
want = "TCP" if "UDP=0" in a.inf else "UDP"
way = "UDP" if "UDP: the stream by UDP" in text else "TCP"
if way == "UDP" and "on over TCP from byte" in text:
    way = "UDP, then TCP"
print("MiNTnet rig (ARAnyM, FreeMiNT 1.17.0, nfeth): the stream by %s" % way)
for l in text.splitlines():
    if "10 s:" in l or "frames shown" in l or "UDP:" in l:
        print("  " + l[13:])
glog = open(os.path.join(gw, "gate.log")).read().strip().splitlines()
for l in glog[-2:]:
    print("  gateway: " + l)
ok = rc == 0 and way == want and "frames shown" in text
print("mintnet: %s" % ("played to the end by %s" % way if ok else "FAILED (%s, expected %s; the run %s)" %
                       (way, want, "passed" if rc == 0 else "failed")))
sys.exit(0 if ok else 1)
