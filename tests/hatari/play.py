#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""evideo.prg playing through the Gateway, in Hatari: videogate runs here
with real ffmpeg and aeravid and a stand-in yt-dlp (video/test_videogate.py's),
the video a test card made here; the Atari reaches it through FAKESTNG and
its serial bridge (common/tools/machines.py's network). EVideo starts with
the video's address in its INF and plays it at Space; the rig reads its
NatFeats lines and takes screenshots while it plays and after the end.

    python3 tests/hatari/play.py WORK MACHINE [--rate BYTES_A_SECOND] [--secs N] [--ui] [--files] [--perf]

MACHINE as machines.py names it (ST:mono, Falcon-4:256, Falcon-4:16, TT:ttmed ...).
Exit 1 when it didn't play to the end, or a frame was refused.
"""
import argparse
import json
import os
import shutil
import struct
import subprocess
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
ap.add_argument("--rate", type=int, default=120000, help="the serial bridge's bytes a second")
ap.add_argument("--secs", type=int, help="the test card's length (8; with --ui 40)")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":95"))
ap.add_argument("--nvdi", action="store_true", help="NVDI 5 too (the reference configuration on Falcon-4:256)")
ap.add_argument("--ui", action="store_true", help="also: Settings' pages, Open URL, pause, 10 s on, a dialog over the picture")
ap.add_argument("--files", action="store_true", help="also: Save as... once it has played whole, then Open... of that file, played")
ap.add_argument("--auto", action="store_true", help="Size and Frames a second on Auto: measured, and changed once "
                "(the other runs hold Auto's first size and rate)")
ap.add_argument("--udp-drop", type=int, default=0, help="every Nth datagram lost at the bridge (1: all: the fallback to TCP)")
ap.add_argument("--udp-swap", type=int, default=0, help="every Nth datagram behind the next")
ap.add_argument("--title", default="", help="the card's title (its window's title shows it)")
ap.add_argument("--clip", default=None, help="a film instead of the test card (build/clips/zoom.mp4: large frames in "
                "true color)")
ap.add_argument("--inf", default="", help="more INF lines, as KEY=VALUE;KEY=VALUE (with --auto: AUTO=2,1;FPS=1)")
ap.add_argument("--perf", action="store_true", help="also: the Performance window (open from the INF): its figures while "
                "it plays, a click to its small view, the INF's LOADWINDOW at the end")
ap.add_argument("--tiles", action="store_true", help="Frames: Tiles (CODEBOOK=2) and the Gateway's gauge verdict said tiles (aeravid's "
                "AERAVID_GAUGE_VERDICT=1): T frames from about 5 s of the video, the screen then compared with a V stream's")
ap.add_argument("--back", action="store_true", help="after the end: Left (10 s back, in memory) and its picture in the palette it was shown in "
                "(use with a clip of scenes: a palette each, videogate 1.11)")
ap.add_argument("--prg", default=os.path.join(ROOT, "binary", "evideo.prg"), help="another evideo.prg (an older release against this Gateway)")
ap.add_argument("--shots", default="", help="seconds of the video to take a shot at while it plays, 2,4 (shot-2s.png...)")
ap.add_argument("--radio", action="store_true", help="Frames: Tiles chosen in Settings (the radio, OK) instead of CODEBOOK=2 in the INF; "
                "with the gauge's verdict forced as --tiles: T frames, and CODEBOOK=2 in the INF at the end")
ap.add_argument("--old-aeravid", metavar="COMMIT", help="the Gateway's aeravid and videogate as they were at this "
                "EVideo commit (an older Gateway's: f905a0da72, Gateway 1.89's and 1.90's, sends f8's palette as "
                "registers 0-255, and V frames whatever vq asks)")
a = ap.parse_args()
if a.secs is None:
    a.secs = 40 if a.ui else 20 if a.perf else 8
if a.ui and "UDP=" not in a.inf:
    # (--ui over TCP: its jumps take a stream faster than the video plays ("past what has come"),
    # and the serial stand-in carries the UDP way at about 25 KB/s, its line's limit, the
    # Gateway leaving frames out; UDP's pause is --perf's, its new sessions the library's and
    # --udp-drop's, its rate the EtherNEC rig's, docs/UDP.md 1. UDP=1 runs it over UDP)
    a.inf = (a.inf + ";" if a.inf else "") + "UDP=0"

if a.tiles:
    a.inf = (a.inf + ";" if a.inf else "") + "CODEBOOK=2"
if a.tiles or a.radio:
    os.environ["AERAVID_GAUGE_VERDICT"] = "1"
work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
old_src = None
if a.old_aeravid:
    os.makedirs(work)
    old_src = os.path.join(work, "aeravid-%s.c" % a.old_aeravid)
    old_vg = os.path.join(work, "videogate-%s.py" % a.old_aeravid)
    for name, dest in (("aeravid.c", old_src), ("videogate.py", old_vg)):
        with open(dest, "wb") as f:
            f.write(subprocess.run(["git", "-C", ROOT, "show", "%s:video/%s" % (a.old_aeravid, name)],
                                   stdout=subprocess.PIPE, check=True).stdout)
else:
    old_vg = None
gate, page, srv = card.gateway(work, a.secs, 3 if a.ui else 0, aeravid_src=old_src, videogate_src=old_vg,
                               **({"src": a.clip, "title": "Busy film"} if a.clip else {}))
if a.title:
    # (another title for the card: Hebrew, right to left in the window's title, decided 7 Dec 2026)
    kj = os.path.join(work, "gate", "known.json")
    kn = json.load(open(kj, encoding="utf-8"))
    kn[page]["title"] = a.title
    json.dump(kn, open(kj, "w", encoding="utf-8"), ensure_ascii=False)
gw = os.path.join(work, "gate")

r = speed.Rig(os.path.join(work, "atari"), a.machine, nvdi=a.nvdi, display=a.display)
r.extra += r.m.network(a.rate, udp_drop=a.udp_drop, udp_swap=a.udp_swap)
fifo = os.path.join(work, "cmd.fifo")
r.extra += ["--cmd-fifo", fifo]
r.put(a.prg)
r.write("evideo.inf", "NATFEATS=1\n\nLOG=1\n\nGATE=127.0.0.1\n\nGATEPORT=%d\n\nADDRESS=%s\n" % (gate.port, page) +
        ("\nLOADWINDOW=0,0,1,0\n" if a.perf else "") +
        # (the size and rate Auto's first video plays at, held: Auto's change mid-video, in its own run,
        # --auto, would fall in the rows' presses)
        ("\nSIZE=%d\n\nFPS=3\n" % (3 if r.m.screen == "mono" else 1) if not getattr(a, "auto", False) else "") +
        "".join("\n%s\n" % kv for kv in a.inf.split(";") if kv))
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def lines():
    return [l for l in r.console().splitlines() if l.startswith("EVIDEO")]


def undo():
    """the ST's Undo key (Cancel; in a field Esc empties it: guidelines 3.5), through Hatari's command FIFO"""
    with open(fifo, "w") as f:
        f.write("hatari-event keypress 0x61\n")
    time.sleep(2)


def away():
    """the pointer to the screen's bottom right corner (not the menu bar: TOS drops a menu under it)"""
    g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
    r.xdo("mousemove", str(int(g["X"]) + int(g["WIDTH"]) - 3), str(int(g["Y"]) + int(g["HEIGHT"]) - 3))


def count(text):
    return len([l for l in lines() if text in l])


def wait_count(text, n, secs):
    """more lines with text than n, within secs"""
    end = time.time() + secs
    while time.time() < end:
        if count(text) > n:
            return True
        time.sleep(0.3)
    return False


def wait_for(text, secs):
    end = time.time() + secs
    while time.time() < end:
        if any(text in l for l in lines()):
            return True
        time.sleep(0.5)
    return False


try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=300 if a.nvdi else 180)
    desc = r.describe()
    if a.ui:
        away()
        r.still(most=10)
        print(r.shot("idle"))
        r.key("ctrl+comma")
        check(wait_for("EVIDEO settings", 30), "Settings opened")
        time.sleep(2)
        print(r.shot("settings-picture"))
        x, y, w, h = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO settings")][-1].split()[2:6]]
        cwp, chp = 8, (16 if r.m.screen not in ("med", "low") else 8)
        # (the pages' list: Picture, Sound, Library, Gateway, two and a half rows apart)
        r.click(x + 3 * cwp, y + 5 * chp)
        time.sleep(2)
        away()
        print(r.shot("settings-sound"))
        r.click(x + 3 * cwp, y + 7 * chp + chp // 2)
        time.sleep(2)
        away()
        print(r.shot("settings-library"))
        r.click(x + 3 * cwp, y + 10 * chp)
        time.sleep(2)
        away()
        print(r.shot("settings-gateway"))
        undo()
        r.key("ctrl+shift+o")
        time.sleep(3)
        print(r.shot("open-address"))
        undo()
    menu0 = None
    if r.m.screen == "256":
        # (GEM's colors, its registers 0-15 and 255, never the picture's: the menu bar's colors while
        # it plays as before it, decided 10 Dec 2026; an older Gateway sends 0-255, --old-aeravid)
        away()
        r.still(most=10)
        menu0 = r.shot("menu-before")
    if a.radio:
        # Settings' Frames row, the third radio (decided 25 Dec 2026): Tiles, then OK (the dialog's pixel offsets: the
        # radio, OK); the request that follows asks for tiles, and the INF has CODEBOOK=2 at the end
        n = count("EVIDEO settings")
        r.key("ctrl+comma")
        check(wait_count("EVIDEO settings", n, 30), "Settings opened for the Frames radio")
        time.sleep(2)
        sx, sy = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO settings")][-1].split()[2:4]]
        r.click(sx + 409, sy + 109)
        time.sleep(1)
        print(r.shot("settings-tiles"))
        r.click(sx + 399, sy + 232)
        time.sleep(2)
        away()
    r.key("space")
    check(wait_for("request sent", 60), "the request went to the Gateway")
    check(wait_for("EVIDEO status: Playing", 120), "frames came and play")
    for sec in [int(v) for v in a.shots.split(",") if v]:
        end = time.time() + 60
        while time.time() < end and not any(l.startswith("EVIDEO status: Playing: 0:%02d" % sec) for l in lines()):
            time.sleep(0.2)
        print(r.shot("shot-%ds" % sec))
    time.sleep(2)
    away()
    # the codebook's frames (vq=1) for st4, f6, f8 and tc16 from this Gateway, only with Settings' Frames on
    # Codebook (CODEBOOK=1; Original the default, decided 13 Dec 2026); an older Gateway's V frames all the same
    q = any("the codebook's frames" in l for l in lines())
    old_vg = subprocess.run(["git", "-C", ROOT, "show", "%s:video/videogate.py" % a.old_aeravid], stdout=subprocess.PIPE,
                            check=True).stdout if a.old_aeravid else b""
    want_q = (("CODEBOOK=1" in a.inf or "CODEBOOK=2" in a.inf or a.radio) and r.m.screen in ("256", "16", "low", "ttmed", "65536") and
              (not a.old_aeravid or b"vq=1" in old_vg))
    check(q == want_q, "the stream's frames: %s" % ("the codebook's (Q)" if q else "V"))
    playing = r.shot("playing")
    print(playing)
    if menu0:
        from PIL import Image
        bar = (0, 0, 640, 18)
        c0 = set(c for _, c in Image.open(menu0).convert("RGB").crop(bar).getcolors(1 << 16))
        c1 = set(c for _, c in Image.open(playing).convert("RGB").crop(bar).getcolors(1 << 16))
        check(c1 == c0, "256 colors: the menu bar's colors while it plays as before (%d; new: %s)" %
              (len(c1), sorted(c1 - c0)[:4]))
    if a.perf:
        # View > Performance, open at the start as the INF says (its place none on the desk: the
        # engine's own, the desk's bottom); its figures each second while the video plays
        check(any(l.startswith("EVIDEO load window") and l.endswith("full") for l in lines()),
              "the Performance window open from the INF, the regular view")
        # (its figures looked at while it plays: through the serial stand-in the UDP way builds its lead
        # more slowly than TCP, the bridge's window losing a datagram in ten; the rate is the EtherNEC
        # rig's to measure, docs/UDP.md 1)
        # (held for a refill too, docs/DESIGN.md 4: up to 30 s for three looks with frames)
        t_end = time.time() + 30
        while True:
            ld = [l.split() for l in lines() if l.startswith("EVIDEO load cpu")]
            fig = [dict(zip(v[2::2], (int(x) for x in v[3::2]))) for v in ld]
            play = [f for f in fig if f["frames"] > 0]
            if len(play) >= 3 or time.time() > t_end:
                break
            time.sleep(0.5)
        print(r.shot("perf-regular"))
        print("  " + (" ".join(ld[-1]) if ld else "no figures"))
        check(len(play) >= 3, "its figures each second while it plays (%d looks, %d with frames)" % (len(fig), len(play)))
        if play:
            f = play[-1]
            check(0 <= f["cpu"] <= 100 and f["ready"] >= 0 and f["kept"] > 0 and f["bytes"] > 0 and f["rate"] > 0,
                  "the processor, the video ready, kept and the rate given")
        heights = [l for l in lines() if l.startswith("EVIDEO load height")]
        check(heights and all(l.split()[3] == l.split()[5] for l in heights[-3:]), "its rows whole (%s)" %
              (heights[-1] if heights else "no heights"))
        x, y, w, h = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO load window")][-1].split()[3:7]]
        n = count("EVIDEO load window")

        def press():
            """a press held a quarter of a second, as a hand's (xdotool's own click, at once up, can fall
            between two turns of an 8 MHz ST that is busy playing), and the pointer moved a pixel a second
            after: in the rig a mouse packet can be lost while FAKESTNG works (TT:ttmed: the release's,
            the button held for TOS until the next packet, 12 s on, graf_mkstate saying held too;
            Falcon-4:16: the press's). Two pixels, not one: a packet whose head is lost leaves its
            bytes read as keys, and a move of 1 is 0x01, Esc, which stops the video (Falcon-4:256);
            0x02 is the 1 key, which EVideo doesn't use"""
            g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
            r.xdo("mousemove", str(int(g["X"]) + x + w // 2), str(int(g["Y"]) + y + h * 2 // 3))
            time.sleep(0.4)
            r.xdo("mousedown", "1")
            time.sleep(0.25)
            r.xdo("mouseup", "1")
            time.sleep(1)
            r.xdo("mousemove_relative", "--", "2", "0")
        # (pressed while paused: with the network quiet the rig loses no mouse packet, as the volume's)
        held = [l for l in lines() if l.startswith("EVIDEO colors")]
        given = count("EVIDEO colors given")
        np_ = count("status: Paused")
        r.key("space")
        wait_count("status: Paused", np_, 10)
        press()
        if not wait_count("EVIDEO load window", n, 5):
            print("  press again (the first one's packet lost)")
            press()
        check(wait_count("EVIDEO load window", n, 10) and lines() and
              [l for l in lines() if l.startswith("EVIDEO load window")][-1].endswith("line"),
              "a click: the small view")
        if held and held[-1].endswith("held"):
            # the Performance window is EVideo's own: on top, the video keeps its colors (a click on it
            # gave them back, 7 Dec 2026)
            check(count("EVIDEO colors given") == given, "the video's colors kept with the Performance window on top")
        r.key("space")
        time.sleep(3)
        away()
        print(r.shot("perf-small"))
    sound_here = a.machine.split(":")[0] in ("STE", "TT", "Falcon", "Falcon-4", "FireBee")
    vols = []
    if a.ui:
        r.key("space")
        check(wait_for("EVIDEO status: Paused", 20), "Space pauses")
        time.sleep(1)
        print(r.shot("paused"))
        if sound_here:
            # the strip's volume (common's steps, snd.h): a press held at its middle, the volume there
            # heard at once, kept in the INF at the end. Pressed while paused: with the network
            # quiet the rig loses no mouse packet (playing, Hatari lost them under FAKESTNG, and a
            # packet whose head was lost moved the pointer across the bar)
            x, y, w, h = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO work")][-1].split()[2:6]]
            g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
            nv = count("EVIDEO volume")
            for k in range(3):      # (again where the press's packet was lost: --perf's note)
                r.xdo("mousemove", str(int(g["X"]) + x + w - 6 - 7 * 8 + 7 * 4), str(int(g["Y"]) + y + h - 12))
                time.sleep(0.4)
                r.xdo("mousedown", "1")
                time.sleep(0.4)
                r.xdo("mouseup", "1")
                time.sleep(1)
                r.xdo("mousemove_relative", "--", "2", "0")
                if wait_count("EVIDEO volume", nv, 5):
                    break
                print("  the volume pressed again")
            vols = [int(l.split()[2]) for l in lines() if l.startswith("EVIDEO volume")]
            check(wait_count("EVIDEO volume", nv, 10) and len(vols) > nv and 6 <= vols[nv] <= 18,
                  "the strip's volume: a press at its middle (%s)" % (vols[nv:] or "nothing"))
            time.sleep(1)
            away()
            print(r.shot("volume"))
        r.key("space")
        time.sleep(1)
        # the video kept in memory (0.4, decided 6 Dec 2026): 10 s back from 0:05 goes to the start
        # from memory, at once, without asking the Gateway again
        # (0:05 or after: a turn held by a hold for the network can pass over a second's line; waiting for
        # 0:05 alone then waited a minute, and Left came from where the video had got to, 0.14's NVDI row)
        end = time.time() + 60
        while time.time() < end and not any(l.startswith("EVIDEO status: Playing: 0:0") and l[27:28] in "56789"
                                            for l in lines()):
            time.sleep(0.2)
        n, nm, npl = count("request sent"), count("jump in memory"), count("status: Playing")
        nn = count("not in memory")
        r.key("Left")
        # (from memory where it holds the place; a 4 MB machine with NVDI keeps 379 KB, the last 5 s at
        # 1.7's fuller quality: then from the Gateway, as its log says, 0.14)
        mem = wait_count("jump in memory", nm, 10)
        held_not = not mem and count("not in memory") > nn
        check((mem and wait_count("status: Playing", npl, 10) and count("request sent") == n) or
              (held_not and wait_count("status: Playing", npl, 30)),
              "Left from 0:05: from memory, no new request, playing on%s" %
              (" (not held: the Gateway's, as the log says)" if held_not else ""))
        time.sleep(2)
        away()
        print(r.shot("after-left-memory"))
        # past what has come (20 s on): a new request
        n = count("request sent")
        r.key("Right")
        time.sleep(0.5)
        r.key("Right")
        check(wait_count("request sent", n, 30), "Right twice, past what has come: a new request")
        # Left, 10 s back: the picture stays on the screen while the Gateway is asked again (0.3 drew it
        # black, and the times went to 0:00), then plays on
        wait_for("EVIDEO status: Playing", 60)
        time.sleep(1)
        away()
        before = r.shot("before-left")
        n = len([l for l in lines() if "request sent" in l])
        nf = len([l for l in lines() if "status: Fetching the video" in l])
        r.key("Left")
        # (the new stream's head in, the Gateway fetching: where 0.3 drew the picture black)
        end = time.time() + 30
        while time.time() < end and len([l for l in lines() if "status: Fetching the video" in l]) <= nf:
            time.sleep(0.1)
        during = r.shot("during-left")
        wx, wy, ww, wh = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO work")][-1].split()[2:6]]
        from PIL import Image
        top = (wx, wy, wx + ww, wy + 24)
        pb = Image.open(before).convert("RGB").crop(top)
        pd = Image.open(during).convert("RGB").crop(top)
        # (a cleared picture is one color, black or the video's pen 192, all over; the test card kept has
        # many, or on a mono screen a dither of both: the commonest color's share tells them apart)
        def most(im):
            px = list(im.getdata())
            return max(px.count(c) for c in set(px)) * 100 // len(px)
        check(most(pd) < 95, "Left: the picture kept on the screen while the Gateway answers "
              "(the commonest color %d%% of it, %d%% before)" % (most(pd), most(pb)))
        check(wait_for("EVIDEO status: Playing", 60) and len([l for l in lines() if "request sent" in l]) > n,
              "Left: 10 s back, before what is kept: a new request, playing again")
        # a dialog over the playing picture, then closed: the picture drawn again from the copy kept off
        # the screen (the AES's WM_REDRAW), and the video goes on from where it waited
        n = len([l for l in lines() if l.startswith("EVIDEO settings")])
        r.key("ctrl+comma")
        end = time.time() + 20
        while time.time() < end and len([l for l in lines() if l.startswith("EVIDEO settings")]) <= n:
            time.sleep(0.5)
        check(len([l for l in lines() if l.startswith("EVIDEO settings")]) > n, "Settings over the playing video")
        time.sleep(2)
        undo()
        time.sleep(2)
        away()
        print(r.shot("redrawn"))
        # EPlay's controls (decided 7 Dec 2026): + a step of the volume up; the position bar held and
        # dragged, its time following the pointer, the video going there where it is let go. Paused
        # first: with the network quiet the rig loses no mouse packet
        wait_count("status: Playing: ", count("status: Playing: "), 60)  # (Space does nothing before the first frame)
        n = count("status: Paused")
        for k in range(4):
            r.key("space")
            if wait_count("status: Paused", n, 5):
                break
        # (the rig can lose a key's release while FAKESTNG works, and TOS then repeats the key: Space
        # on and on, pause and play (ST:med). A key pressed and let go ends TOS's repeat (a modifier
        # doesn't): Space again; then paused again if it isn't)
        time.sleep(1.5)
        n = count("status: Paused")
        time.sleep(1.5)
        if count("status: Paused") > n + 1:
            print("  Space repeating (its release lost by the rig): pressed again to end it")
            r.key("space")
            time.sleep(1.5)
            for k in range(4):
                if [l for l in lines() if l.startswith("EVIDEO status")][-1].startswith("EVIDEO status: Paused"):
                    break
                n = count("status: Paused")
                r.key("space")
                wait_count("status: Paused", n, 5)
        if sound_here:
            vols = [int(l.split()[2]) for l in lines() if l.startswith("EVIDEO volume")]
            nv = len(vols)
            r.key("plus")
            check(wait_count("EVIDEO volume", nv, 5) and
                  int([l for l in lines() if l.startswith("EVIDEO volume")][-1].split()[2]) == min(24, vols[-1] + 1),
                  "+: the volume a step up (%s)" % [l for l in lines() if l.startswith("EVIDEO volume")][-1:])
            vols = [int(l.split()[2]) for l in lines() if l.startswith("EVIDEO volume")]   # (the INF's, at the end)
        x, y, w, h = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO work")][-1].split()[2:6]]
        g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
        side = 6 + 7 * 8 + 8 + 5 * 8 + 4      # (the strip's side, then the time's: transport.c)
        ys = 2 if a.machine.endswith(":med") else 1     # (ST medium's lines shown twice by Hatari)
        tx0, tx1, ty = x + side, x + w - side, (y + h - 12) * ys
        nm, nr = count("jump in memory"), count("request sent")
        r.xdo("mousemove", str(int(g["X"]) + tx0 + (tx1 - tx0) * 3 // 10), str(int(g["Y"]) + ty))
        time.sleep(0.4)
        r.xdo("mousedown", "1")
        for k in range(1, 9):
            r.xdo("mousemove", str(int(g["X"]) + tx0 + (tx1 - tx0) * (30 + 5 * k) // 100), str(int(g["Y"]) + ty))
            time.sleep(0.3)
        held = r.shot("position-held")
        print(held)
        check(count("jump in memory") == nm and count("request sent") == nr, "the bar held: no jump until it is let go")
        r.xdo("mouseup", "1")
        moved = wait_count("jump in memory", nm, 15) or wait_count("request sent", nr, 15)
        to = [float(l.split("jump in memory to ")[1].split()[0]) for l in lines() if "jump in memory to" in l][nm:]
        check(moved and (not to or abs(to[0] - 0.7 * a.secs) <= 3),
              "let go at 70 %%: the video goes there (%s)" % (to or "a new request"))
        time.sleep(2)
        away()
        print(r.shot("position-let-go"))
    ended = wait_for("EVIDEO ended", a.secs * 6 + 60)
    check(ended, "it played to the end")
    time.sleep(2)
    print(r.shot("ended"))
    if a.back:
        nm = count("jump in memory")
        r.key("Left")
        check(wait_count("jump in memory", nm, 15), "Left after the end: a jump back in memory")
        check(any("the jump's palette: the picture's" in l or "the jump's palette: the stream's first" in l for l in lines()),
              "the jump back: the palette the picture was shown in")
        time.sleep(2)
        away()
        print(r.shot("back"))
    st = [l for l in lines() if l.startswith("EVIDEO status")]
    check(not any("damaged" in l or "doesn't" in l for l in lines()), "no frame refused, no error")
    if a.tiles or a.radio:
        # the tiles' frames (T) where the format has them: st4 (16 colors, ST low), f6 (256 colors), f8
        want_t = r.m.screen in ("256", "16", "low")
        check(any("the tiles' frames (T)" in l for l in lines()) == want_t,
              "the stream's frames: %s" % ("V, then the tiles' (T)" if want_t else "V (no tiles for this screen)"))
    # the sound (DESIGN.md 7): on a machine with DMA or XBIOS sound it starts with the first frame and
    # is the clock; a plain ST asks for none
    if a.machine.split(":")[0] in ("STE", "TT", "Falcon", "Falcon-4", "FireBee"):
        check(count("EVIDEO sound from 0.0 s") >= 1, "the sound from the first frame: " +
              ([l for l in lines() if "sound from" in l] or ["none"])[0])
    elif a.machine.split(":")[0] in ("ST", "ST-1"):
        check(count("EVIDEO sound") == 0, "a plain ST: no sound asked for")
    fl = [l for l in lines() if "frames shown" in l]
    print("  " + (fl[-1] if fl else "no frame count"))
    print("  " + " | ".join(st[-4:]))
    if a.files:
        # File > Save as... (the whole video in memory, played from its start to its end): the family's
        # dialog, the name proposed from the title, Return saves; then File > Open... of it, played to its end
        # without the Gateway (decided 6 Dec 2026)
        def menu_key(key, line):
            """a key that opens a dialog, once more when it didn't (Hatari now and then takes xdotool's
            Control after the key, as at ^Q)"""
            n = count(line)
            r.key(key)
            if not wait_count(line, n, 10):
                print("  %s again" % key)
                r.key(key)
                wait_count(line, n, 10)
            time.sleep(2)
        ns = count("EVIDEO saved")
        menu_key("ctrl+shift+s", "EVIDEO save dialog")
        away()
        print(r.shot("save-as"))
        r.key("Return")
        check(wait_count("EVIDEO saved", ns, 30), "Save as...: saved")
        evd = [n for n in os.listdir(r.hd) if n.lower().endswith(".evd")]
        size = os.path.getsize(os.path.join(r.hd, evd[0])) if evd else 0
        check(evd == [e for e in evd if e.lower() == "testcard.evd"] and size > 1000,
              "the file: %s, %d KB" % (evd, size // 1024))
        with open(os.path.join(r.hd, evd[0]), "rb") as f:
            data = f.read()
        kinds, i = "", 0
        while i + 8 <= len(data):
            kinds += chr(data[i])
            i += 8 + int.from_bytes(data[i + 4:i + 8], "big")
        sound = struct.unpack(">H", data[18:20])[0] if len(data) > 20 else 0
        if r.m.screen in ("256", "16", "low", "ttmed"):
            check(kinds[:2] == "HP", "the file's first packets: the head, then the palette the stream began with (%s)" % kinds[:4])
        # (the frames V, or the codebook's Q: not both in one file; the tiles' T among them where the gauge said)
        check(i == len(data) and kinds[0] == "H" and kinds[-1] == "E" and "K" in kinds and set(kinds) <= set("HPVQTKAE") and
              not ("V" in kinds and "Q" in kinds) and (kinds.count("V") + kinds.count("Q") + kinds.count("T")) > 0 and
              (("A" in kinds) == (sound != 0)),
              "its packets whole: head, %d frames%s, %d pictures kept, %d of sound (%d), the end" %
              (kinds.count("V") + kinds.count("Q") + kinds.count("T"), " (Q)" if "Q" in kinds else "", kinds.count("K"), kinds.count("A"), sound))
        gate.stop()             # (the Gateway gone: the file plays on its own)
        nf, ne = count("EVIDEO file opened"), count("EVIDEO ended")
        menu_key("ctrl+o", "EVIDEO open dialog")
        away()
        print(r.shot("open"))
        r.key("Down")
        time.sleep(1)
        r.key("Return")
        check(wait_count("EVIDEO file opened", nf, 30), "Open...: the file opened")
        # a jump in the file, all of it in memory: 10 s on from 0:01 is its last second (7 s of 8),
        # from the picture kept at 5 s, the frames and the sound between replayed (the end-of-run
        # check: it plays from its place)
        # (once the whole file is in memory: it is read at the network's pace, about 100 KB/s here)
        def played_from(sec):
            return any(l.startswith("EVIDEO status: Playing: 0:0") and int(l.split("Playing: 0:")[1][:2]) >= sec
                       for l in lines()[nf_at:])
        nf_at = len(lines())
        end = time.time() + 40
        while not played_from(3) and time.time() < end:
            time.sleep(0.3)
        check(played_from(3), "the file playing at 0:03")
        if played_from(3):
            nm = count("jump in memory")
            r.key("Right")
            check(wait_count("jump in memory", nm, 10), "Right in the file: a jump in memory")
        check(wait_count("EVIDEO ended", ne, a.secs * 6 + 60), "and played to its end, the Gateway stopped")
        if sound:
            check(count("EVIDEO sound from 0.0 s") >= 2, "with its sound")
        time.sleep(1)
        print(r.shot("file-ended"))
    r.key("ctrl+q")
    done = wait_for("EVIDEO done", 15)
    if not done:
        # (Hatari now and then takes xdotool's Control after the key: once more, and said)
        print("  ^Q again")
        r.key("ctrl+q")
        done = wait_for("EVIDEO done", 15)
    # each jump in memory plays from its place: the next time shown is the place's, not the picture
    # kept before it (the frames between replayed unseen, the sound's packets among them passed over)
    ev, bad_jumps, jumps = lines(), [], 0
    for i, l in enumerate(ev):
        if "jump in memory to" in l:
            jumps += 1
            to = float(l.split("jump in memory to ")[1].split()[0])
            nxt = [m for m in ev[i + 1:] if m.startswith("EVIDEO status: Playing: ")]
            if nxt:
                mm, ss = nxt[0].split("Playing: ")[1].split()[0].split(":")
                if int(mm) * 60 + int(ss) < int(to) - 1:
                    bad_jumps.append("%s s shown %s:%s" % (to, mm, ss))
    if jumps:
        check(not bad_jumps, "%d jumps in memory, each playing from its place%s" %
              (jumps, (": " + ", ".join(bad_jumps)) if bad_jumps else ""))
    check(done, "quit")
    if a.radio:
        inf = open(os.path.join(r.hd, "evideo.inf"), errors="replace").read()
        check("CODEBOOK=2" in inf, "Frames: Tiles chosen in Settings: CODEBOOK=2 in the INF at the end")
    check(any(l.startswith("AERA term") for l in r.console().splitlines()),
          "the terminate handler ran at the end (common's term.c: nothing left to put away)")
    if a.ui and sound_here:
        infs = [n for n in os.listdir(r.hd) if n.lower() == "evideo.inf"]
        inf = open(os.path.join(r.hd, infs[0]), errors="replace").read() if infs else ""
        check(("VOLUME=%d" % vols[-1]) in inf if vols else False, "the INF keeps the volume")
    # Write a log is on (LOG=1): evideo.log beside the program, with the run's lines
    logs = [n for n in os.listdir(r.hd) if n.lower() == "evideo.log"]
    text = open(os.path.join(r.hd, logs[0]), errors="replace").read() if logs else ""
    check(all(t in text for t in ("EVideo ", "to the Gateway", "the Gateway answered: HTTP/1.0 200", "the video: ",
                                  "ended", "quit")), "evideo.log written: the request, the answer, the video, the end")
    # the way the stream came (docs/UDP.md): by UDP from videogate 1.5 on, TCP with UDP=0 or an older Gateway,
    # TCP after UDP where no datagram comes (--udp-drop 1)
    way = "tcp" if ("UDP=0" in a.inf or (a.old_aeravid and b"udp=" not in old_vg)) else \
        "fallback" if a.udp_drop == 1 else "udp"
    by_udp = "UDP: the stream by UDP" in text
    fell = "on over TCP from byte" in text
    got_way = "fallback" if by_udp and fell else "udp" if by_udp else "tcp"
    # (an 8 MHz ST through the serial stand-in takes about 6 KB/s, and the bridge's window loses what comes
    # faster: its stream falls back to TCP, as it should on such a link; the ST's UDP is measured on the
    # EtherNEC rig, docs/UDP.md 1)
    ok_way = got_way == way or (way == "udp" and got_way == "fallback" and a.machine.startswith("ST"))
    check(ok_way, "the stream's way: %s (%s)" % (got_way, "expected " + way if got_way != way else way))
    if a.perf:
        infs = [n for n in os.listdir(r.hd) if n.lower() == "evideo.inf"]
        inf = open(os.path.join(r.hd, infs[0]), errors="replace").read() if infs else ""
        lw = [l for l in inf.splitlines() if l.startswith("LOADWINDOW=")]
        check(lw and lw[-1].endswith(",1,1"), "the INF keeps the window open in its small view (%s)" % (lw[-1] if lw else "none"))
finally:
    r.stop()
    gate.stop()
    srv.shutdown()
glog = open(os.path.join(gw, "gate.log")).read().strip().splitlines()
print("  gateway: " + (glog[-1] if glog else "-"))
print("play on %s: %s" % (desc if 'desc' in dir() else a.machine, "all passed" if not failed else "%d FAILED" % failed))
sys.exit(1 if failed else 0)
