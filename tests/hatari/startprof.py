#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Where the program's start goes, by function (common's gemprof.py, Profiler(whole=True)): the profiler on from
the boot to the program's end, EVideo started with its window drawn and ended with ^Q; the whole session's
instructions and cycles by the ELF's functions, for two builds side by side (the speed rig's "the program
started, window drawn" row slower than the last release: the hub, 24 Dec 2026).

    python3 tests/hatari/startprof.py WORK MACHINE --prg A.prg --elf A.elf [--out FILE]

Prints the functions, the most cycles first, and writes them (instructions, cycles, name) to FILE for a diff.
"""
import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import gemprof  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("machine")
ap.add_argument("--prg", required=True)
ap.add_argument("--elf", required=True)
ap.add_argument("--out")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":93"))
a = ap.parse_args()
work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
p = gemprof.Profiler(os.path.join(work, "prof"), a.machine, a.elf, display=a.display, whole=True)
r = p.rig
shutil.copy(a.prg, os.path.join(work, "evideo.prg"))
r.put(os.path.join(work, "evideo.prg"))
r.write("evideo.inf", "NATFEATS=1\n\nSIZE=%d\n\nFPS=3\n" % (3 if r.m.screen == "mono" else 1))
try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=300)
    r.still()
    r.key("ctrl+q")
    rows = p.whole_run()
finally:
    p.stop()
for ins, cyc, name in rows[:25]:
    print("%10d %10d  %s" % (ins, cyc, name))
if a.out:
    with open(a.out, "w") as f:
        for ins, cyc, name in rows:
            f.write("%d %d %s\n" % (ins, cyc, name))
