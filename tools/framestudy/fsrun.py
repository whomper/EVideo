#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""FSBENCH.TTP (make -C tools/framestudy) on one machine: fsdump.py's
files for one case and size, each way unpacked and timed.

    python3 tools/framestudy/fsrun.py WORK MACHINE CASE FMT WxH [--secs 5]

Prints a line a way: the bytes a second at 12.5 frames a second, and the
milliseconds a frame takes to unpack on the machine (its average, worst).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import speed  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("machine")
ap.add_argument("case")
ap.add_argument("fmt")
ap.add_argument("size")
ap.add_argument("--secs", type=float, default=5)
a = ap.parse_args()
work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
files = os.path.join(work, "fsb")
subprocess.run([sys.executable, os.path.join(HERE, "fsdump.py"), files, a.case, a.fmt, a.size, "--secs", str(a.secs)],
               check=True, stdout=subprocess.DEVNULL)
r = speed.Rig(os.path.join(work, "atari"), a.machine, display=os.environ.get("RIG_DISPLAY", ":96"))
d = os.path.join(r.hd, "FS")
os.makedirs(d, exist_ok=True)
for f in os.listdir(files):
    shutil.copy(os.path.join(files, f), os.path.join(d, f))
try:
    r.put(os.path.join(ROOT, "build", "framestudy", "FSBENCH.TTP"))
    r.start("C:\\FSBENCH.TTP", ready="FSB done", boot=1800)
    desc = r.describe()
    lines = [l for l in r.console().splitlines() if l.startswith("FSB ")]
finally:
    r.stop()
print("FSBENCH on %s: %s %s %s, %g s" % (desc, a.case, a.fmt, a.size, a.secs))
sums, tl_sums = set(), set()
for l in lines:
    m = re.match(r"FSB C:\\FS\\(\w+)\.FSB( \((?:vid_frame|fast C|movep|bytes)\))?: frames (\d+), ms (\d+), average (\d+) ms a frame, "
                 r"worst (\d+), bytes (\d+), sum (\w+)", l)
    if m:
        n = int(m.group(3))
        print("  %-2s%-12s %6.1f KB/s  %4s ms a frame (worst %s)" % (
            m.group(1), m.group(2) or "", (int(m.group(7)) + 8 * n) / n * 12.5 / 1024, m.group(5), m.group(6)))
        if m.group(1) == "TL":
            tl_sums.add(m.group(8))
        elif "fast" not in (m.group(2) or ""):
            sums.add(m.group(8))
    elif l != "FSB done":
        print("  " + l)
print("  the screens after: %s" % ("all the same" if len(sums) == 1 else "DIFFER: %s" % sorted(sums)))
tl_want = os.path.join(files, "TL.SUM")
if tl_sums and os.path.exists(tl_want):
    want = open(tl_want).read().strip()
    print("  TL's screen (lossy: its own sum, from the coder's pens): %s" % (
        "as the coder has it (%s)" % want if tl_sums == {want} else "DIFFERS: %s, wanted %s" % (sorted(tl_sums), want)))
