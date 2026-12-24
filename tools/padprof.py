#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The speed rig's timed build linked at a release's places modulo 256 (the hub, 24 Dec 2026; common/tools/profpad.py).

    python3 tools/padprof.py RELEASE.ELF OUT.ELF [OBJ ...]

RELEASE.ELF is the release's shipped link with its map beside it (RELEASE.ELF.map: relink the release's objects
with -Wl,-Map,RELEASE.ELF.map -o RELEASE.ELF). The profiled objects (make PROFILE=20 build/atari-prof/evideo.elf)
are linked again with pads (common/atari/codepad.S) after the objects that move, until every symbol outside the
objects named (build/atari/OBJ.o and build/atari-prof/OBJ.o: the ones the candidate's own changes, or a sync of
common/, made, whose symbols move inside them) is where the release has it. gem and main (the profile's own) are
always left out. Then elf2tos.py makes the program for tests/hatari/speed.py --prg. The release itself is padded
the same way (from its own tree) so that both are timed at the same places.
"""
import os
import shlex
import subprocess
import sys

if len(sys.argv) < 3:
    sys.exit(__doc__)
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ship, out, extra = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3:]
os.chdir(root)
make = subprocess.run(["make", "-n", "-W", "build/atari-prof/version.c", "PROFILE=20", "build/atari-prof/evideo.elf"],
                      capture_output=True, text=True).stdout
link = shlex.split([l for l in make.splitlines() if "link.ld" in l][0])
i = link.index("-o")
del link[i:i + 2]
cmd = ["python3", "common/tools/profpad.py", "--ship", ship, "--out", out, "--cpu=-m68000", "--dir", out + ".pads"]
for o in ["gem", "main"] + extra:
    cmd += ["--exclude", "build/atari/%s.o" % o, "--exclude", "build/atari-prof/%s.o" % o]
sys.exit(subprocess.run(cmd + ["--"] + link).returncode)
