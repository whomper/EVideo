# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The Hatari rigs' Gateway: videogate running here with real ffmpeg and
aeravid and a stand-in yt-dlp (video/test_videogate.py's), its one video a
test card made here (play.py, speed.py). With EVIDEO_GATEWAY=1 in the
environment, the service is the gateway/ copy (videogate.py and aeravid.c
as AERA-Gateway installs them: its regression gate's step 2)."""
import json
import os
import stat
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
GATEWAY = os.environ.get("EVIDEO_GATEWAY") == "1"
sys.path.insert(0, os.path.join(ROOT, "gateway" if GATEWAY else "video"))
import test_videogate as tv  # noqa: E402


def gateway(work, secs):
    """videogate serving a test card of secs seconds in work/gate (its gate.log there):
    (the Gate, the video's address, the web server to shut down)"""
    gw = os.path.join(work, "gate")
    www = os.path.join(gw, "www")
    os.makedirs(www)
    clip = os.path.join(www, "card.mkv")
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                    "testsrc2=size=640x360:rate=25:duration=%d" % secs, "-c:v", "ffv1", clip], check=True)
    srv, wport = tv.serve(www)
    page = "http://127.0.0.1:%d/watch?v=card" % wport
    known = {page: {"title": "Test card", "channel": "AERA", "duration": secs, "width": 640, "height": 360,
                    "fps": 25, "is_live": False, "url": "http://127.0.0.1:%d/card.mkv" % wport}}
    with open(os.path.join(gw, "known.json"), "w") as f:
        json.dump(known, f)
    yt = os.path.join(gw, "yt-dlp")
    with open(yt, "w") as f:
        f.write(tv.STANDIN % os.path.join(gw, "known.json"))
    os.chmod(yt, os.stat(yt).st_mode | stat.S_IEXEC)
    if GATEWAY:
        tv.AERAVID = os.path.join(work, "aeravid")
        subprocess.run(["cc", "-O2", "-Wall", "-Werror", "-o", tv.AERAVID, os.path.join(ROOT, "gateway", "aeravid.c"),
                        "-lm"], check=True)
    else:
        subprocess.run(["make", "-s", "-C", ROOT, "build/host/aeravid"], check=True)
        tv.AERAVID = os.path.join(ROOT, "build", "host", "aeravid")
    return tv.Gate(gw, ["--allow-local"]), page, srv
