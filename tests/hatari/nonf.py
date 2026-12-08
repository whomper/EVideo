#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""evideo.prg with NatFeats off (no NATFEATS= in its INF), as a user has
it: it starts, its window comes, ^Q quits it, and no CRASH.LOG is written
(the gate's boot with NatFeats off: standards/TEST-MATRIX.md, the core six).

    python3 tests/hatari/nonf.py WORK [MACHINE]

MACHINE: Falcon-4:16 (the default). Exit 1 when it didn't quit or crashed.
"""
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import speed  # noqa: E402

work = os.path.abspath(sys.argv[1])
machine = sys.argv[2] if len(sys.argv) > 2 else "Falcon-4:16"
shutil.rmtree(work, ignore_errors=True)
r = speed.Rig(os.path.join(work, "atari"), machine, display=os.environ.get("RIG_DISPLAY", ":92"))
r.put(os.path.join(ROOT, "binary", "evideo.prg"))
r.write("evideo.inf", "LOG=1\n")
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def differs(a, b):
    res = subprocess.run(["compare", "-metric", "AE", a, b, "null:"], capture_output=True, text=True)
    try:
        return int(float(res.stderr.split()[0])) > 0
    except (ValueError, IndexError):
        return True


try:
    r.start("C:\\evideo.prg", ready="", boot=180)
    print(r.describe())
    log = os.path.join(r.hd, "evideo.log")

    def logged(text, secs):
        """text in evideo.log within secs (no NatFeats: the log is how the rig sees it)"""
        end = time.time() + secs
        while time.time() < end:
            if os.path.exists(log) and text in open(log, errors="replace").read():
                return True
            time.sleep(1)
        return False
    check(logged("to play a video", 180), "started: its window up (evideo.log's first status)")
    time.sleep(3)
    r.still(most=20)
    up = r.shot("started")
    check(not any(l.startswith("EVIDEO") for l in r.console().splitlines()), "no NatFeats line (NatFeats off)")
    r.key("ctrl+q")
    check(logged("quit", 60), "^Q: evideo.log says it quit")
    time.sleep(3)
    r.still(most=20)
    down = r.shot("quit")
    check(differs(up, down), "EVideo's window gone (the desktop back)")
    check(not any(f.upper() == "CRASH.LOG" for f in os.listdir(r.hd)), "no CRASH.LOG")
finally:
    r.stop()
print("nonf: %s" % ("passed" if not failed else "%d FAILED" % failed))
sys.exit(1 if failed else 0)
