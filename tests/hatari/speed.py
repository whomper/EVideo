#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EVideo's speed rig (the guidelines' Speed, common/tests/speed/speed.py):
the profiled build (make PROFILE=20 build/atari-prof/evideo.prg) on one of
the family's machines, the user's actions one at a time, each one's longest
stretch between event calls (AESGAP) against the guidelines' time. The
video is play.py's test card through the real videogate and FAKESTNG.

    python3 tests/hatari/speed.py WORK MACHINE [--prg PRG]

MACHINE as machines.py names it: ST and Falcon-4 for a change's figures
(the stock machines: an 8 MHz ST, a Falcon as sold). Exit 1 when an action
is over its time.
"""
import argparse
import os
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
ap.add_argument("machine")
ap.add_argument("--prg", default=os.path.join(ROOT, "build", "atari-prof", "evideo.prg"))
ap.add_argument("--rate", type=int, default=120000, help="the serial bridge's bytes a second")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":93"))
ap.add_argument("--nvdi", action="store_true")
ap.add_argument("--log", action="store_true", help="Write a log on (LOG=1): evideo.log written as it goes")
ap.add_argument("--inf", default="", help="more INF lines, as KEY=VALUE;KEY=VALUE (UDP=0: the TCP way)")
ap.add_argument("--tiles", action="store_true", help="Frames: Tiles (CODEBOOK=2) and the gauge's verdict said tiles (AERAVID_GAUGE_VERDICT=1): T frames from about 5 s")
ap.add_argument("--secs", type=int, default=120, help="the test card's length: longer where the rows outlast it "
                "(Falcon-4, a menu tried again: the video ended before the last row, 8 Dec 2026)")
a = ap.parse_args()
if a.tiles:
    a.inf = (a.inf + ";" if a.inf else "") + "CODEBOOK=2"
    os.environ["AERAVID_GAUGE_VERDICT"] = "1"

work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
# (120 s: long enough that the video still plays at the last row; with 40 the card ended before
# the Performance window's rows, and they timed a still window, 7 Dec 2026)
gate, page, srv = card.gateway(work, a.secs)

r = speed.Rig(os.path.join(work, "atari"), a.machine, nvdi=a.nvdi, display=a.display)
r.extra += r.m.network(a.rate)
fifo = os.path.join(work, "cmd.fifo")
r.extra += ["--cmd-fifo", fifo]
shutil.copy(a.prg, os.path.join(work, "evideo.prg"))
r.put(os.path.join(work, "evideo.prg"))
# (Auto's first size and rate held: its change mid-video would fall in the rows)
r.write("evideo.inf", "NATFEATS=1\n\n" + ("LOG=1\n\n" if a.log else "") + "GATE=127.0.0.1\n\nGATEPORT=%d\n\nADDRESS=%s\n" % (gate.port, page) +
        "\nSIZE=%d\n\nFPS=3\n" % (3 if r.m.screen == "mono" else 1) +
        "".join("\n%s\n" % kv for kv in a.inf.split(";") if kv))


def lines():
    return [l for l in r.console().splitlines() if l.startswith("EVIDEO")]


def undo():
    """the Undo key (Cancel), through Hatari's command FIFO"""
    with open(fifo, "w") as f:
        f.write("hatari-event keypress 0x61\n")


def wait_for(text, secs, after=0):
    end = time.time() + secs
    while time.time() < end:
        if any(text in l for l in lines()[after:]):
            return True
        time.sleep(0.5)
    return False


def away():
    """the pointer off the window and the menu bar"""
    g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
    r.xdo("mousemove", str(int(g["X"]) + int(g["WIDTH"]) - 3), str(int(g["Y"]) + int(g["HEIGHT"]) - 3))


def settings_key():
    """^, once more when Settings didn't open (a key lost while FAKESTNG works on an 8 MHz ST: its
    Esc after would stop the video)"""
    n = len(lines())
    r.key("ctrl+comma")
    for k in range(4):
        if wait_for("EVIDEO settings", 4, n):
            return
        print("  Settings again")
        r.key("ctrl+comma")
    if not wait_for("EVIDEO settings", 4, n):
        raise RuntimeError("Settings didn't open")


# The rows accepted over 0.9's figures, the owner's decisions (a pair against the last release
# names these as known, not as a change of its own)
ACCEPTED = [
    ("ST", "Open URL opened", 180, "the last ten videos' list, decided 9 Dec 2026"),
    ("Falcon-4", "Open URL opened", 70, "the same list, a taller dialog drawn by TOS (55 in 0.9), "
     "decided 10 Dec 2026"),
]

rc = 1
try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=300 if a.nvdi else 180)
    away()
    # About (the desk menu's first item) and a pop-up (Settings, Picture's Size), opened and closed:
    # the family's short set before a release (decided 14 Dec 2026)
    r.act("About opened", speed.ABOUT_ST if r.st and r.m.screen in ("low", "med") else speed.DIALOG,
          lambda: r.menu(24, 27))
    r.act("About closed", speed.WINDOW, undo)
    r.act("Settings opened", speed.DIALOG, settings_key)

    def size_popup():
        """Picture's Size pop-up: 39 characters into the dialog, its first row"""
        x, y = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO settings")][-1].split()[2:4]]
        r.click(x + 314, y + (21 if r.m.screen in ("med", "low") else 42))
    r.act("A pop-up opened (Picture's Size)", speed.DIALOG, size_popup)
    r.act("The pop-up closed", speed.KEY, undo)
    r.act("Settings closed: the window drawn again", speed.WINDOW, undo)
    r.act("Open URL opened", speed.DIALOG, lambda: r.key("ctrl+shift+o"))
    r.act("Open URL closed", speed.WINDOW, undo)
    n = len(lines())
    r.key("space")
    if not wait_for("EVIDEO status: Playing", 120, n):
        raise RuntimeError("it didn't play")
    time.sleep(3)
    r.act("Pause (Space): the strip's Play/Pause", speed.KEY, lambda: r.key("space"))
    # (while it plays the turns are a sliced job's, the guidelines' JOB time: a key's own stretch is
    # Pause's above, Play's comes with the turns after it, which come before the AES's next call)
    job = speed.JOB_000 if r.st else speed.JOB_030
    r.act("Play again (Space), and its turns", job, lambda: r.key("space"), moving=True)
    time.sleep(3)
    r.act("Settings over the playing video", speed.DIALOG, settings_key, moving=True)
    r.act("Settings closed: the picture and the strip drawn again", speed.WINDOW, undo, job=True, moving=True)
    r.act("Playing: the frames and the strip's times (its turns)", job, lambda: time.sleep(6), moving=True)
    # View > Performance (decided 6 Dec 2026): opened from the menu (the View title the third, its
    # one item; the menu bar's rows 16 high on the rig's screens), its look each second in a turn of
    # its own while the video plays under it, a click to its small view. The menu and the click while
    # paused: while it plays FAKESTNG loses most mouse packets, on the ST and on a Falcon alike (with
    # the 40 s card they came only because the video had ended, 7 Dec 2026)
    def press_until(key, text, tries=6):
        """key, again until its status line comes (a key lost while FAKESTNG works)"""
        n = len(lines())
        for k in range(tries):
            r.key(key)
            if wait_for(text, 4, n):
                return
        r.lost_input("%s: %r didn't come" % (key, text))
        raise RuntimeError("%s: %r didn't come" % (key, text))

    def perf_menu():
        """View > Performance, once more when no window came"""
        n = len(lines())
        r.menu(148, 27)
        for k in range(6):
            if wait_for("EVIDEO load window", 6, n):
                return
            print("  View > Performance again")
            r.menu(148, 27)
        r.lost_input("View > Performance: no window came")
        raise RuntimeError("View > Performance: no window came")
    press_until("space", "EVIDEO status: Paused.")
    r.act("View > Performance opened (paused)", speed.WINDOW, perf_menu, moving=True)
    press_until("space", "EVIDEO status: Playing")
    r.act("Playing, the Performance window open (its turns)", job, lambda: time.sleep(6), moving=True)
    press_until("space", "EVIDEO status: Paused.")
    x, y, w, h = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO load window")][-1].split()[3:7]]
    r.act("The Performance window: a click, its small view (paused)", speed.WINDOW,
          lambda: r.click(x + w // 2, y + h * 2 // 3), moving=True)
    if any("EVIDEO status: The end." in l for l in lines()):
        raise RuntimeError("the video ended before the last row: its rows timed a still window")
    rc = r.report()
    for mach, what, ms, why in ACCEPTED:
        if a.machine.startswith(mach.split("-")[0]) and (mach != "ST" or r.st):
            print("  accepted: %s up to %d ms (%s)" % (what, ms, why))
except speed.KeyboardLost as e:
    # (Hatari's, not EVideo's: common's speed.py, 8 Dec 2026) the machine, the Gateway and the site
    # stopped, and the rig run once more; a second one fails it
    gate.stop()
    srv.shutdown()
    speed.again_once(r, e)
finally:
    r.stop()
    gate.stop()
    srv.shutdown()
sys.exit(rc)
