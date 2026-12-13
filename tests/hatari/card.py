# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The Hatari rigs' Gateway: videogate running here with real ffmpeg and
aeravid and a stand-in yt-dlp (video/test_videogate.py's), its one video a
test card made here (play.py, speed.py). With EVIDEO_GATEWAY=1 in the
environment, the service is the gateway/ copy (videogate.py and aeravid.c
as AERA-Gateway installs them: its regression gate's step 2)."""
import json
import shutil
import os
import stat
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
GATEWAY = os.environ.get("EVIDEO_GATEWAY") == "1"
sys.path.insert(0, os.path.join(ROOT, "gateway" if GATEWAY else "video"))
import test_videogate as tv  # noqa: E402


def slow_server(folder, delay):
    """the test's web server, each answer delay seconds late: a site as slow to give the video as
    YouTube's, so that the Gateway's head comes well before the first frame"""
    import http.server
    import threading
    import time

    class Slow(tv.Quiet):
        def do_GET(self):
            time.sleep(delay)
            super().do_GET()
    port = tv.free_port()
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", port), lambda *a, **k: Slow(*a, directory=folder, **k))
    srv.handle_error = lambda *a: None
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, port


def gateway(work, secs, delay=0, src=None, start=0, title="Test card", aeravid_src=None, videogate_src=None):
    """videogate serving a test card of secs seconds in work/gate (its gate.log there), its site
    delay seconds slow to answer; with src a film of the corpus instead (docs/CORPUS.md), secs of it
    from start; with aeravid_src and videogate_src that aeravid.c and videogate.py in place of
    this repo's (an older Gateway's): (the Gate, the video's address, the web server to shut down)"""
    gw = os.path.join(work, "gate")
    www = os.path.join(gw, "www")
    os.makedirs(www)
    clip = os.path.join(www, "card.mkv")
    if src:
        subprocess.run(["ffmpeg", "-v", "error", "-ss", str(start), "-i", src, "-t", str(secs), "-an",
                        "-vf", "scale=640:360", "-c:v", "ffv1", clip], check=True)
    else:
        subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                        "testsrc2=size=640x360:rate=25:duration=%d" % secs, "-c:v", "ffv1", clip], check=True)
    srv, wport = slow_server(www, delay) if delay else tv.serve(www)
    page = "http://127.0.0.1:%d/watch?v=card" % wport
    known = {page: {"title": title, "channel": "AERA", "duration": secs, "width": 640, "height": 360,
                    "fps": 25, "is_live": False, "url": "http://127.0.0.1:%d/card.mkv" % wport}}
    with open(os.path.join(gw, "known.json"), "w") as f:
        json.dump(known, f)
    yt = os.path.join(gw, "yt-dlp")
    with open(yt, "w") as f:
        f.write(tv.STANDIN % (os.path.join(gw, "known.json"), os.path.join(gw, "lookups")))
    os.chmod(yt, os.stat(yt).st_mode | stat.S_IEXEC)
    if aeravid_src:
        tv.AERAVID = os.path.join(work, "aeravid")
        subprocess.run(["cc", "-O2", "-w", "-o", tv.AERAVID, aeravid_src, "-lm"], check=True)
    elif GATEWAY:
        tv.AERAVID = os.path.join(work, "aeravid")
        subprocess.run(["cc", "-O2", "-Wall", "-Werror", "-o", tv.AERAVID, os.path.join(ROOT, "gateway", "aeravid.c"),
                        "-lm"], check=True)
    else:
        subprocess.run(["make", "-s", "-C", ROOT, "build/host/aeravid"], check=True)
        tv.AERAVID = os.path.join(ROOT, "build", "host", "aeravid")
    script = None
    if videogate_src:
        script = os.path.join(gw, "videogate.py")
        shutil.copy(videogate_src, script)
        shutil.copy(os.path.join(ROOT, "gateway", "aeragate.py"), gw)
    return tv.Gate(gw, ["--allow-local"], script=script), page, srv
