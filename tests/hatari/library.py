#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""File > Library... in Hatari: evideo.prg, already signed in to a stand-in
Jellyfin of this file's (its INF's LIB... keys), browses it through
FAKESTNG and plays one of its episodes through the real videogate (jf=:
the Gateway reaches the same stand-in on 127.0.0.1, --jellyfin-port, as
it reaches Jellyfin on its own machine), from where it was stopped; where it is
stopped, and that it was watched to its end, are told back to Jellyfin.

    python3 tests/hatari/library.py WORK MACHINE [--secs 12]

The steps:
  - Shift+^L opens the window; its first tab, Continue watching, asks
    /UserItems/Resume (videos) with the key, never in an address;
  - Return plays its one episode: the Gateway asked jf=EPISODE&key=... (the
    key masked in evideo.log), videogate asks the stand-in for the item and
    its stream with the key in its header; the video plays from 4 s;
  - Clr Home stops it: /Sessions/Playing/Stopped with the episode and a
    place past 4 s;
  - Return again plays it from where the stand-in now says, to its end:
    /UserPlayedItems/EPISODE;
  - the Shows tab (Right): the series, Return its season, Return its
    episodes.
"""
import argparse
import io
import json
import os
import shutil
import sys
import threading
import time
from http.server import ThreadingHTTPServer
from urllib.parse import urlsplit, parse_qs

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import speed  # noqa: E402
import card  # noqa: E402
tv = card.tv

UID = "0a1b2c3d4e5f60718293a4b5c6d7e8f9"
KEY = "f00dfeedf00dfeedf00dfeedf00dfeed"
DEVICE = "evideo-rig-0001"
SERIES = "dd00000000000000000000000000000d"
SEASON = "ee00000000000000000000000000000e"
EPISODE = "ff000000000000000000000000000001"

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("machine")
ap.add_argument("--secs", type=int, default=12)
ap.add_argument("--hebrew", action="store_true", help="the series and its episode named in Hebrew: drawn right to left")
ap.add_argument("--perf", action="store_true", help="the Performance window open from the INF as well (it took every "
                "idle turn, and the library's rows never came: 0.6)")
ap.add_argument("--signin", action="store_true", help="signed out at the start, the server given bare (127.0.0.1:PORT): "
                "Settings > Library, the password, Sign in (a 16-pixel system font: Falcon-4:256, ST:mono)")
ap.add_argument("--rate", type=int, default=120000)
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":95"))
a = ap.parse_args()
SERIES_NAME, EP_NAME = ("אותות", "כרטיס הבדיקה") if a.hebrew else ("Signals", "The Test Card")


def picture():
    from PIL import Image
    im = Image.new("RGB", (64, 64), (220, 20, 20))
    im.paste((20, 20, 220), (32, 0, 64, 64))
    b = io.BytesIO()
    im.save(b, "JPEG", quality=90)
    return b.getvalue()


class Jellyfin(tv.Quiet):
    """Jellyfin as libjf.c (the Atari's browsing) and videogate (the item, its stream) ask it: every
    request kept, each answered only with the MediaBrowser header's key (the pictures but)"""
    asked = []
    place = [40000000]          # the episode's place, ticks (4 s); 0 once played to its end
    played = [False]
    secs = 12

    def authed(self):
        return 'Token="%s"' % KEY in (self.headers.get("Authorization") or "")

    def js(self, v, code=200):
        b = json.dumps(v).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def episode(self):
        return {"Id": EPISODE, "Name": EP_NAME, "Type": "Episode", "MediaType": "Video",
                "SeriesName": SERIES_NAME, "SeriesId": SERIES, "SeasonName": "Season 1", "ParentIndexNumber": 1,
                "IndexNumber": 1, "RunTimeTicks": Jellyfin.secs * 10000000, "ImageTags": {"Primary": "t1"},
                "UserData": {"PlaybackPositionTicks": Jellyfin.place[0], "Played": Jellyfin.played[0]},
                "MediaStreams": [{"Type": "Video", "Width": 640, "Height": 360, "RealFrameRate": 25.0},
                                 {"Type": "Audio"}]}

    @staticmethod
    def items(*it):
        return {"Items": list(it), "TotalRecordCount": len(it), "StartIndex": 0}

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(n).decode(errors="replace")
        Jellyfin.asked.append(("POST", self.path, self.authed(), body))
        u = urlsplit(self.path)
        if u.path == "/Users/AuthenticateByName":
            # the sign-in: its name and password in the body, the key answered
            v = json.loads(body or "{}")
            if v.get("Username") == "viewer" and v.get("Pw") == "secret":
                return self.js({"User": {"Id": UID, "Name": "viewer"}, "AccessToken": KEY})
            return self.js({}, 401)
        if not self.authed():
            return self.js({}, 401)
        if u.path == "/Sessions/Playing/Stopped":
            try:
                Jellyfin.place[0] = int(json.loads(body).get("PositionTicks") or 0)
            except ValueError:
                pass
        elif u.path == "/UserPlayedItems/%s" % EPISODE:
            Jellyfin.played[0], Jellyfin.place[0] = True, 0
        self.send_response(204)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_GET(self):
        Jellyfin.asked.append(("GET", self.path, self.authed(), ""))
        u = urlsplit(self.path)
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
        if u.path.endswith("/Images/Primary"):
            b = picture()
            self.send_response(200)
            self.send_header("Content-Type", "image/jpeg")
            self.send_header("Content-Length", str(len(b)))
            self.end_headers()
            self.wfile.write(b)
            return
        if not self.authed():
            return self.js({}, 401)
        types = q.get("IncludeItemTypes", "")
        if u.path == "/Users/Me":
            return self.js({"Id": UID, "Name": "viewer"})
        if u.path == "/UserItems/Resume":
            return self.js(self.items(self.episode()) if Jellyfin.place[0] else self.items())
        if u.path == "/Items" and q.get("Ids") == EPISODE:
            return self.js(self.items(self.episode()))
        if u.path == "/Items" and types == "Series":
            return self.js(self.items({"Id": SERIES, "Name": SERIES_NAME, "Type": "Series", "ProductionYear": 2026,
                                       "ChildCount": 1, "ImageTags": {"Primary": "t1"}}))
        if u.path == "/Items" and types == "Season" and q.get("ParentId") == SERIES:
            return self.js(self.items({"Id": SEASON, "Name": "Season 1", "Type": "Season", "IndexNumber": 1,
                                       "SeriesId": SERIES, "SeriesName": SERIES_NAME, "ChildCount": 1}))
        if u.path == "/Items" and types == "Episode" and q.get("ParentId") == SEASON:
            return self.js(self.items(self.episode()))
        if u.path == "/Items":
            return self.js(self.items())
        if u.path == "/Videos/%s/stream" % EPISODE and q.get("static") == "true":
            self.path = "/card.mkv"
            f = self.send_head()
            if f:
                try:
                    shutil.copyfileobj(f, self.wfile)
                except OSError:
                    pass
                f.close()
            return
        self.send_error(404)


work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
gw = os.path.join(work, "gate")
www = os.path.join(gw, "www")
os.makedirs(www)
import subprocess  # noqa: E402
subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=640x360:rate=25:duration=%d" % a.secs,
                "-f", "lavfi", "-i", "aevalsrc=0.6*sin(2*PI*440*t):s=44100:d=%d" % a.secs,
                "-c:v", "ffv1", "-c:a", "flac", os.path.join(www, "card.mkv")], check=True)
Jellyfin.secs = a.secs
jport = tv.free_port()
jf = ThreadingHTTPServer(("127.0.0.1", jport), lambda *x, **k: Jellyfin(*x, directory=www, **k))
jf.handle_error = lambda *x: None
threading.Thread(target=jf.serve_forever, daemon=True).start()
with open(os.path.join(gw, "yt-dlp"), "w") as f:
    f.write("#!/bin/sh\necho 2099.01.01\n")
os.chmod(os.path.join(gw, "yt-dlp"), 0o755)
subprocess.run(["make", "-s", "-C", ROOT, "build/host/aeravid"], check=True)
tv.AERAVID = os.path.join(ROOT, "build", "host", "aeravid")
gate = tv.Gate(gw, ["--allow-local", "--jellyfin-port", str(jport)])

r = speed.Rig(os.path.join(work, "atari"), a.machine, display=a.display)
r.extra += r.m.network(a.rate)
fifo = os.path.join(work, "cmd.fifo")
r.extra += ["--cmd-fifo", fifo]
r.put(os.path.join(ROOT, "binary", "evideo.prg"))
if a.signin:
    # (signed out, the server as a user types it: its address and port, no http://)
    acct = "LIBSERVER=127.0.0.1:%d\n\nLIBUSER=viewer\n\nLIBDEVICE=%s\n" % (jport, DEVICE)
else:
    acct = "LIBSERVER=http://127.0.0.1:%d\n\nLIBUSER=viewer\n\nLIBUID=%s\n\nLIBKEY=%s\n\nLIBDEVICE=%s\n" % (jport, UID, KEY,
                                                                                               DEVICE)
r.write("evideo.inf", "NATFEATS=1\n\nLOG=1\n\nGATE=127.0.0.1\n\nGATEPORT=%d\n\nLIBRARY=1\n\n" % gate.port + acct +
        # (Auto's first size and rate held: its change mid-video would fall in the rows' presses)
        "\nSIZE=%d\n\nFPS=3\n" % (3 if r.m.screen == "mono" else 1) + ("\nLOADWINDOW=0,0,1,0\n" if a.perf else ""))
failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failed += not ok


def lines():
    return [l for l in r.console().splitlines() if l.startswith("EVIDEO")]


def count(text):
    return len([l for l in lines() if text in l])


def wait_count(text, n, secs):
    end = time.time() + secs
    while time.time() < end:
        if count(text) > n:
            return True
        time.sleep(0.3)
    return False


def asked(pred, secs=40):
    end = time.time() + secs
    while time.time() < end:
        if any(pred(q) for q in Jellyfin.asked):
            return True
        time.sleep(0.3)
    return False


def away():
    g = dict(l.split("=") for l in r.xdo("getwindowgeometry", "--shell", r.win()).split())
    r.xdo("mousemove", str(int(g["X"]) + int(g["WIDTH"]) - 3), str(int(g["Y"]) + int(g["HEIGHT"]) - 3))


def key_until(keyname, text, n, secs=20, tries=3):
    """a key, again where nothing came (the rig loses keys while FAKESTNG works: play.py's notes)"""
    for k in range(tries):
        r.key(keyname)
        if wait_count(text, n, secs):
            return True
        print("  %s again" % keyname)
    return False


try:
    r.start("C:\\evideo.prg", ready="EVIDEO ready", boot=180)
    desc = r.describe()
    away()
    if a.signin:
        # Settings > Library: the password typed, Sign in, OK (the places the 16-pixel font's: the
        # dialog's from its line, the page's rows as Settings puts them)
        check(key_until("ctrl+comma", "EVIDEO settings", count("EVIDEO settings")), "^,: Settings")
        sx, sy = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO settings")][-1].split()[2:4]]
        time.sleep(1)
        r.click(sx + 45, sy + 120)          # (Library, the list's third)
        time.sleep(2)
        print(r.shot("settings-library"))
        r.click(sx + 250, sy + 129)         # (the Password field)
        time.sleep(1)
        r.type("secret")
        time.sleep(1)
        r.click(sx + 240, sy + 152)         # (Sign in)
        check(asked(lambda q: q[0] == "POST" and q[1].startswith("/Users/AuthenticateByName"), 30),
              "Sign in with the server given bare (127.0.0.1:%d): Jellyfin asked" % jport)
        time.sleep(3)
        print(r.shot("signed-in"))
        r.key("Return")                     # (OK)
        time.sleep(3)
        lg = [x for x in os.listdir(r.hd) if x.lower() == "evideo.log"]
        t = open(os.path.join(r.hd, lg[0]), errors="replace").read() if lg else ""
        check("signed in to the library as viewer" in t, "signed in (evideo.log: %s)" %
              ([l for l in t.splitlines() if "library" in l][-1:] or ["nothing"])[0][-80:])
    check(key_until("ctrl+shift+l", "EVIDEO library window", count("EVIDEO library window")),
          "Shift+^L: the library window open")
    check(asked(lambda q: q[1].startswith("/UserItems/Resume") and "MediaTypes=Video" in q[1] and q[2]),
          "Continue watching asked (/UserItems/Resume, videos), with the key in its header")
    time.sleep(4)
    print(r.shot("library"))
    # an episode from where it was stopped
    n = count("request sent")
    r.key("Down")               # (the first row picked: Return acts on the row picked)
    time.sleep(1)
    check(key_until("Return", "request sent", n), "Down, Return: the episode asked of the Gateway")
    check(asked(lambda q: q[1].startswith("/Videos/%s/stream" % EPISODE) and q[2]),
          "videogate asked the stand-in for its stream, with the key in its header")
    check(wait_count("EVIDEO sound from 4.0 s", 0, 60) or wait_count("EVIDEO status: Playing: 0:04", 0, 60),
          "it plays from where it was stopped (4 s)")
    time.sleep(3)
    away()
    print(r.shot("playing"))
    nposts = len([q for q in Jellyfin.asked if q[0] == "POST"])
    # (the video's window on top by itself once the episode was chosen: Clr Home is its)
    # (again until it stops: on an 8 MHz ST the rig loses keys while FAKESTNG works)
    key_until("Home", "EVIDEO status: Stopped", count("EVIDEO status: Stopped"), secs=6, tries=5)
    check(asked(lambda q: q[0] == "POST" and q[1] == "/Sessions/Playing/Stopped" and EPISODE in q[3] and q[2]),
          "Clr Home: where it stopped told to Jellyfin (/Sessions/Playing/Stopped)")
    stopped = [q for q in Jellyfin.asked if q[1] == "/Sessions/Playing/Stopped"]
    ticks = json.loads(stopped[-1][3]).get("PositionTicks", 0) if stopped else 0
    check(ticks > 40000000, "its place past 4 s: %.1f s" % (ticks / 1e7))
    # again, to its end: watched
    time.sleep(2)
    n = count("request sent")
    r.key("ctrl+shift+l")      # (the library window on top again)
    time.sleep(3)
    r.key("Down")
    time.sleep(1)
    check(key_until("Return", "request sent", n), "Return again: from its new place")
    check(wait_count("EVIDEO ended", count("EVIDEO ended"), a.secs * 6 + 60), "played to its end")
    check(asked(lambda q: q[0] == "POST" and q[1].startswith("/UserPlayedItems/%s" % EPISODE) and q[2]),
          "watched to its end told to Jellyfin (/UserPlayedItems)")
    # the Shows tab: the series, its season, its episodes
    r.key("ctrl+shift+l")
    time.sleep(2)
    # (the Shows tab, the third: clicked where it is, its window's place from the window's line)
    wx, wy = [int(v) for v in [l for l in lines() if l.startswith("EVIDEO library window")][-1].split()[3:5]]
    r.click(wx + 260, wy + 42)
    check(asked(lambda q: "IncludeItemTypes=Series" in q[1]), "Shows: the series asked")
    time.sleep(3)
    r.key("Down")
    time.sleep(1)
    r.key("Return")
    check(asked(lambda q: "IncludeItemTypes=Season" in q[1] and "ParentId=" + SERIES in q[1]), "Return: its seasons")
    time.sleep(3)
    r.key("Down")
    time.sleep(1)
    r.key("Return")
    check(asked(lambda q: "IncludeItemTypes=Episode" in q[1] and "ParentId=" + SEASON in q[1]), "Return: its episodes")
    time.sleep(3)
    print(r.shot("episodes"))
    r.key("ctrl+q")
    done = wait_count("EVIDEO done", 0, 20)
    if not done:
        r.key("ctrl+q")
        done = wait_count("EVIDEO done", 0, 20)
    check(done, "quit")
    # the key in no address (the Atari's requests and videogate's), and in no log
    check(not any(KEY in q[1] for q in Jellyfin.asked), "the key in no address asked of Jellyfin")
    if a.signin:
        inf = open(os.path.join(r.hd, [x for x in os.listdir(r.hd) if x.lower() == "evideo.inf"][0]), errors="replace").read()
        check("LIBSERVER=http://127.0.0.1:%d\r\n" % jport in inf or "LIBSERVER=http://127.0.0.1:%d\n" % jport in inf,
              "the INF keeps the server made an address: http://127.0.0.1:%d" % jport)
    logs = [x for x in os.listdir(r.hd) if x.lower() == "evideo.log"]
    text = open(os.path.join(r.hd, logs[0]), errors="replace").read() if logs else ""
    check("jf=%s&key=****" % EPISODE in text and KEY not in text,
          "evideo.log: the request with jf= and the key masked, the key nowhere in it")
    glog = open(os.path.join(gw, "gate.log"), errors="replace").read()
    check(KEY not in glog and EPISODE not in glog, "the Gateway's log: neither the key nor the item")
finally:
    r.stop()
    gate.stop()
    jf.shutdown()
print("library on %s: %s" % (desc if 'desc' in dir() else a.machine, "all passed" if not failed else "%d FAILED" % failed))
sys.exit(1 if failed else 0)
