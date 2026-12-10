# EVideo's corpus

What the rigs play besides the test card (the guidelines' 1.7): real films as the Gateway and Direct
serve them, fetched into `build/clips/` by `tools/clips.sh` and never committed. The test card
(`tests/hatari/card.py`, made by ffmpeg for each run) stays for the rigs that check a picture pixel
for pixel.

| Case | What it exercises | Source |
|---|---|---|
| `bbb480.webm`, 2:00 for 20 s (typical) | an animated film's ordinary scene: a still background, a figure moving; the Gateway's stream at 56-104 KB/s in 64 colours, 76-140 in 239 (240x135, 12.5 a second) | *Big Buck Bunny* (c) Blender Foundation, CC BY 3.0, peach.blender.org; the 480p VP9 transcode on Wikimedia Commons |
| `bbb480.webm`, 6:00 for 20 s (heavy) | the camera moving, most pixels changing each frame: the most the link and the drawing carry | the same |
| `zoom.mp4` (made) | every pixel changing every frame, with a tone: the worst case for the stream, the refill hold and the sound | made by `tools/clips.sh` with ffmpeg's `mandelbrot` and `sine` sources |

The speed rows' typical and heavy cases are the first two, named in the speed rig's report (from
0.11; 0.10's rows were timed on the test card).
