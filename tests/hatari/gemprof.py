#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Where a playing turn's time goes, by function (common's gemprof.py): the
profiled build in Hatari's CPU profiler, play.py's test card through the
real videogate and FAKESTNG, as speed.py plays it.

    python3 tests/hatari/gemprof.py WORK MACHINE [--prg PRG] [--elf ELF] [--turns N] [--inf KEY=V;...]

PRG and ELF the profiled build's (make PROFILE=20 build/atari-prof/evideo.prg):
a pair of builds compared so shows which of the app's work a longer stretch is
(the hub's ask for a row slower than the last release, 13 Dec 2026). Each
action profiles from just before it to the app's next event call:
  playing          N turns while the video plays (the strip's times, frames)
  Settings over    the dialog opened over the playing video
"""
import argparse
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import gemprof  # noqa: E402
import card  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("machine")
ap.add_argument("--prg", default=os.path.join(ROOT, "build", "atari-prof", "evideo.prg"))
ap.add_argument("--elf", default=os.path.join(ROOT, "build", "atari-prof", "evideo.elf"))
ap.add_argument("--rate", type=int, default=120000, help="the serial bridge's bytes a second")
ap.add_argument("--turns", type=int, default=4, help="playing turns profiled, one at a time")
ap.add_argument("--inf", default="", help="more INF lines, as KEY=VALUE;KEY=VALUE (UDP=0: the TCP way)")
ap.add_argument("--perf-click", action="store_true", help="also: paused, View > Performance, and the click "
                "to its small view profiled (speed.py's row)")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":93"))
a = ap.parse_args()

work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
gate, page, srv = card.gateway(work, 120)
p = gemprof.Profiler(os.path.join(work, "prof"), a.machine, a.elf, display=a.display, top=12)
r = p.rig
r.extra += r.m.network(a.rate)
prg = os.path.join(work, "evideo.prg")
gemprof.with_symbols(a.elf, a.prg, prg)
r.put(prg)
r.write("evideo.inf", "NATFEATS=1\n\nGATE=127.0.0.1\n\nGATEPORT=%d\n\nADDRESS=%s\n" % (gate.port, page) +
        "\nSIZE=%d\n\nFPS=3\n" % (3 if r.m.screen == "mono" else 1) +
        "".join("\n%s\n" % kv for kv in a.inf.split(";") if kv))


def lines():
    return [l for l in r.console().splitlines() if l.startswith("EVIDEO")]


def wait_for(text, secs, after=0):
    end = time.time() + secs
    while time.time() < end:
        if any(text in l for l in lines()[after:]):
            return True
        time.sleep(0.5)
    return False


def undo():
    with open(p.fifo, "w") as f:
        f.write("hatari-event keypress 0x61\n")


try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=180)
    n = len(lines())
    r.key("space")
    if not wait_for("EVIDEO status: Playing", 120, n):
        raise RuntimeError("it didn't play")
    time.sleep(8)
    # (the PRG has no symbols: the profiled build says where player_step is, the text's place from it)
    at = [l for l in lines() if l.startswith("EVIDEO text at ")]
    if not at:
        raise RuntimeError("no 'EVIDEO text at' line: not the profiled build")
    p.base = int(at[-1].split()[3], 16) - p.by_name["player_step"]
    p.break_at = "$%x" % (p.base + p.by_name["evnt_multi_"])
    p.debug("profile on")
    time.sleep(1)
    for k in range(a.turns):
        print(p.action("playing, turn %d" % (k + 1), lambda: None, settle=2))
    # (the key lost while FAKESTNG works, as speed.py's settings_key says: the profile then runs to the app's
    # next event call and shows nothing of the dialog: asked again until Settings is there)
    for tries in range(5):
        n = len(lines())
        out = p.action("Settings over the playing video", lambda: r.key("ctrl+comma"), settle=4)
        if any(l.startswith("EVIDEO settings") for l in lines()[n:]):
            break
        print("  (Settings didn't open: again)")
    print(out)
    undo()
    time.sleep(2)
    if a.perf_click:
        time.sleep(2)
        for k in range(6):      # (again where the key was lost while FAKESTNG works: speed.py's way)
            n = len(lines())
            r.key("space")
            if wait_for("EVIDEO status: Paused", 5, n):
                break
        else:
            raise RuntimeError("Space didn't pause")
        for k in range(6):
            n = len(lines())
            r.menu(148, 27)
            if wait_for("EVIDEO load window", 6, n):
                break
        time.sleep(3)
        x, y, w, h = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO load window")][-1].split()[3:7]]
        print(p.action("The Performance window: a click, its small view (paused)",
                       lambda: r.click(x + w // 2, y + h * 2 // 3), settle=4))
finally:
    p.stop()
    gate.stop()
    srv.shutdown()
