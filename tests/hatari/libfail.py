#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""evideo.prg starting with the library window open (its INF's LIBWINDOW) while
the library's server and the Gateway fail (decided 13 Dec 2026: 0.13 crashed two
seconds after a start that followed a Gateway that didn't answer). Each way of
failing is one start; a crash (the crash catcher's lines in EVIDEO.LOG, or no
"EVIDEO ready") fails it.

    python3 tests/hatari/libfail.py WORK [MACHINE] [--ways refused,reset,garbage,slow,half]

The ways: refused (nothing listens), reset (the connection taken and closed),
garbage (200 with bytes that aren't JSON), slow (taken, never answered), half
(an answer cut off in its middle).
"""
import argparse
import os
import shutil
import socket
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import speed  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("work")
ap.add_argument("machine", nargs="?", default="Falcon-4:256")
ap.add_argument("--ways", default="refused,reset,garbage,slow,half")
ap.add_argument("--secs", type=int, default=25, help="seconds each start is watched")
ap.add_argument("--junk", action="store_true", help="free memory filled with a pattern before EVideo starts "
                "(tests/hatari/junk: a real Atari's memory after a reset)")
ap.add_argument("--display", default=os.environ.get("RIG_DISPLAY", ":95"))
a = ap.parse_args()


def server(way, stop):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    if way == "refused":
        s.close()
        return port
    s.listen(8)
    s.settimeout(0.5)
    body = {"garbage": b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 300\r\n\r\n" +
            bytes(range(256)) + b"{\"Items\":[{\"Name\":" * 3,
            "half": b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 4000\r\n\r\n"
            b"{\"Items\":[{\"Id\":\"0123456789abcdef0123456789abcdef\",\"Name\":\"\xd7\xa8\xd7\x95\xd7\x9e\xd7\x99 -",
            }.get(way, b"")

    def run():
        held = []
        while not stop.is_set():
            try:
                c, _ = s.accept()
            except socket.timeout:
                continue
            except OSError:
                return
            try:
                c.recv(4096)
                if way == "slow":
                    held.append(c)
                    continue
                if body:
                    c.sendall(body)
                c.close()
            except OSError:
                pass
        s.close()
    threading.Thread(target=run, daemon=True).start()
    return port


work = os.path.abspath(a.work)
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
bad = 0
for way in a.ways.split(","):
    stop = threading.Event()
    jport = server(way, stop)
    gport = server(way, stop)
    r = speed.Rig(os.path.join(work, way), a.machine, display=a.display)
    r.extra += r.m.network(45000)
    if a.junk:
        import subprocess
        subprocess.run(["make", "-s", "-C", os.path.join(HERE, "junk")], check=True)
        # (started from the desktop, it fills free memory and then starts
        # C:\\EVIDEO.PRG: from AUTO it took the Falcon's screen mode away)
        r.put(os.path.join(ROOT, "build", "junk", "JUNK.PRG"))
    prg = os.path.join(work, way + ".prg.d", "evideo.prg")
    os.makedirs(os.path.dirname(prg))
    shutil.copy(os.environ.get("LIBFAIL_PRG", os.path.join(ROOT, "binary", "evideo.prg")), prg)
    r.put(prg)
    r.write("evideo.inf", "NATFEATS=1\n\nLOG=1\n\nGATE=127.0.0.1\n\nGATEPORT=%d\n\nLIBRARY=1\n\n"
            "LIBSERVER=http://127.0.0.1:%d\n\nLIBUSER=viewer\n\nLIBUID=0123456789abcdef0123456789abcdef\n\n"
            "LIBKEY=00112233445566778899aabbccddeeff\n\nLIBDEVICE=rig\n\nLIBWINDOW=20,40,300,240,1\n\n"
            "ADDRESS=http://127.0.0.1:%d/watch?v=card\n" % (gport, jport, gport))
    ready = False
    try:
        r.start("C:\\JUNK.PRG" if a.junk else "C:\\evideo.prg", ready="EVIDEO ready", boot=180)
        ready = True
        time.sleep(4)
        r.key("space")                  # (and the video asked of a Gateway failing the same way)
        time.sleep(a.secs)
        r.key("ctrl+q")
        time.sleep(5)
    except RuntimeError as e:
        print("  %s: %s" % (way, e))
    finally:
        r.stop()
        stop.set()
    logs = [n for n in os.listdir(r.hd) if n.lower() == "evideo.log"]
    text = open(os.path.join(r.hd, logs[0]), errors="replace").read() if logs else ""
    crash = "bombs" in text or any(n.lower() == "crash.log" for n in os.listdir(r.hd))
    ok = ready and not crash and "quit" in text
    bad += not ok
    print("%s  %s: %s" % ("ok  " if ok else "FAIL", way, "a crash: " + text[text.find("----"):][:300] if crash else
                          "started, failed as it should, quit" if ok else "didn't start or quit"), flush=True)
print("libfail on %s: %s" % (a.machine, "all passed" if not bad else "%d FAILED" % bad))
sys.exit(1 if bad else 0)
