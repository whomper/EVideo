# EVideo: design (draft 1, 5 Dec 2026)

EVideo is the AERA video viewer: a GEM program that plays a video from the internet in a window, on every
Atari the family runs on. It is a new program in the family (decided 5 Dec 2026; AERA-Atari's guidelines,
section 8). This document is the design the work follows; what a user sees is marked **open**, with its
number in section 10, where it is a proposal and not yet decided.

Contents: 1 the two routes, 2 what the measurements say, 3 the stream format and the Gateway's protocol,
4 the player on the Atari, 5 the settings, 6 the machines, 7 sound, 8 tests, 9 the phase plan, 10 open
questions.

## 1. The two routes

Decided 5 Dec 2026: the user picks the route in Settings.

| | Through the Gateway | Direct |
|---|---|---|
| Machines | every Atari: ST, STE, TT, Falcon, the fast ones | CT63, FireBee, V4SA |
| Who fetches | the AERA Gateway's `video` service, port 8780, with yt-dlp | the Atari, over HTTP(S) (TLS.OVL / TLSFB.OVL) or from its disk |
| Who decodes | ffmpeg on the AERA Gateway | FFmpeg 7.1 (LGPL; h264 + aac) on the Atari, as an overlay |
| What reaches the Atari | the picture already in the screen's own format, as the 16-pixel groups that changed (section 3), and sound as the machine plays it | an MP4 (H.264 + AAC) |
| The Atari's work | copy bytes to the screen and the sound ring | decode, convert colour, copy |
| What limits it | the network (2) | the CPU (2) |

**Direct cannot play YouTube.** yt-dlp is what finds a YouTube video's streams: Python, kept up to date
weekly against YouTube's changes, and since 2025 with a JavaScript runtime for YouTube's signatures. None of that
runs on an Atari. Direct therefore plays what needs no yt-dlp: an MP4 on the Atari's disk, and an MP4 at a
plain HTTP(S) address (the Internet Archive, a PeerTube instance's file link, a file on the home
network). YouTube and the other sites yt-dlp knows go through the Gateway. **Open (D3):** Direct's scope
is that; and whether the Gateway should also hand a fast machine a ready MP4 (section 10, D3).

## 2. What the measurements say

From AERA-Atari's `common/tests/vidbench` (videnc.py makes a .VID as the Gateway would; VIDBENCH.TTP shows it
on the Atari) and the hub's QEMU counts of FFmpeg 7.1.

**Through the Gateway, the Atari's CPU is never the limit; the network is.** At 12.5 frames a second, with an
ordered (Bayer 4x4) dither and a lossy delta threshold (a group is sent only when it differs from what the
screen shows by more than 8 a gun, on average); both are essential: a Floyd-Steinberg dither's dots crawl, and
exact deltas resend every group whose dots flipped between two near colours.

| Format | Picture | KB/s at 12.5 fps |
|---|---|---|
| mono (1 plane) | 320x200 | 56 |
| st4 (4 planes) | 320x200 | 186 |
| f8 (8 planes) | 320x200 | 376 |
| tc16 (RGB565) | 320x200 | 720 |
| st4 | 160x96 | 45 |
| f8 | 160x96 | 88 |

What the network gives is not measured yet for EVideo (the NetUSBee's rate is being asked for). The family's
one figure: EFTP's downloads on a real Falcon with a NetUSBee went from 40 to 75 KB/s with STinG's Delay at
10 (guidelines 7.1). If that holds, through the Gateway the picture is **mono 320x200 or a 160x96 colour
picture at 12.5 fps**, plus the sound (7), and larger or more colourful pictures need a lower frame rate or
the disk (section 10, D4). The design does not depend on the figure: the user sets size, colours and rate,
and the Gateway paces itself to what the link takes (3.4).

**Direct, the CPU is the limit** (instructions a second, counted under QEMU):

| Stream | Decode | With colour conversion |
|---|---|---|
| 144p H.264 | 57-72 M | ~74-88 M |
| 240p H.264 | 153-196 M | ~198-239 M |
| 360p H.264 | 248-346 M | (not on a CT63 or FireBee) |
| AAC sound | ~12 M | |

So: a CT63 (68060 at 95 MHz) 144p only; a FireBee 144p comfortably, 240p only with corners cut (skipped
deblocking, no B-frames); a V4SA 144p and likely 240p. The H.264 decoder is about 1 MB of code, so it is an
overlay (`VDEC.OVL`), loaded only when Direct is chosen, as TLS.OVL is.

## 3. The stream format and the Gateway's protocol (EVideo's own)

EVideo owns the protocol and the `video` service's code; AERA-Gateway's session commits, installs and
releases it (guidelines 7.3). The service lives in this repo at `video/videogate.py` with its tests, and
AERA-Gateway takes it with a `tools/sync-video.sh` of a named EVideo commit, as it takes EPlay's radiogate.

### 3.1 Requests

HTTP/1.0 requests, one a connection, as radiogate's:

```
GET /version                       -> "videogate 1.0, ffmpeg 6.1, yt-dlp 2026.11.30"
GET /info?url=URL                  -> text/plain, one "key<TAB>value" a line, UTF-8:
                                      title, channel, duration (s), width, height, fps, live (0/1)
GET /play?url=URL&fmt=F&w=W&h=H&fps=R&snd=S&at=SECONDS&kbs=K&par=P
                                   -> 200, Content-Type: application/x-aera-video, then the stream (3.2)
GET /info?jf=ITEM&key=TOKEN        -> a video in Jellyfin: the same lines, and series, season, episode
                                      (0 none), resume (where the user stopped, s)
GET /play?jf=ITEM&key=TOKEN&fmt=F&...   (the same parameters as an address's)
```

Jellyfin (decided 6 Dec 2026, AERA-Atari `standards/LIBRARY.md`): the video is named by its Jellyfin item id
(32 hex digits, or the GUID with dashes) and the token EVideo signed in for; videogate reaches Jellyfin only
on the Gateway's own loopback (127.0.0.1, `--jellyfin-port`, 8096), so the Atari never names a host for it. The
token goes in the MediaBrowser header, never in an address: ffmpeg is given a one-off address on videogate's
proxy, which adds the header, and the lease ends with the video. Jellyfin's own transcoding is not used.
Its refusals: 403 "Jellyfin refused the key", 404 "no such video in Jellyfin", 415 "not a video", 502
"Jellyfin isn't answering on the Gateway."; the log names neither the token, the item nor its title.

`/play`'s parameters (all checked; out of range is 400 with one line saying why):

| Name | Values | Meaning |
|---|---|---|
| `fmt` | `mono`, `st2`, `st4`, `f6`, `f8`, `tc16`, `c8` (`c16` with 0.5) | the screen's own format (3.3) |
| `w`, `h` | w a multiple of 16, 16-640; h 8-480 | the most the picture may take, in the screen's pixels: the Gateway fits the video inside, its shape kept, the width a multiple of 16, and says the size in `H` |
| `par` | 25-400 (100) | the screen's pixel, its width over its height x 100 (ST medium 50) |
| `col` | `screen`, `grey`, `bw` | Settings' Colours: grey turns the video grey before it is reduced, bw also gives the palette black and white only |
| `pal` | 4 or 16 x `RRGGBB` | `st2`, `st4` with "The video's own colours" off: the screen's colours, which the Gateway dithers to (the Atari's palette left alone) |
| `fps` | 100 x frames a second, 200-2500 | 12.5 fps is 1250 |
| `snd` | `none`, `u8m`, `s8m`, `s8s`, `s16s`, with `@RATE` | the sound as the machine's hardware plays it (7) |
| `at` | seconds | where to start: seeking is a new `/play` |
| `kbs` | KB/s, 8-4000, 0 none | the most the Atari wants a second; the Gateway lowers the threshold's quality before it goes over (3.4) |

Errors are radiogate's way: a status and one line "videogate: why" (400 a parameter, 403 not from the home
network, 404 no such video, 502 the site doesn't answer or yt-dlp failed, 503 too many at once). The rules
are aeragate's: the home network only, or `--allow`; never back home without `--allow-local`; the log names
who watched which host, how long and how much, never the address's path or the title.

### 3.2 The stream

After the HTTP header, a series of packets, big-endian as the 68000 reads them. Each packet:

```
u8  type      'H' head, 'P' palette, 'V' video frame, 'A' sound, 'W' working, 'E' end
u8  flags     V: bit 0 a whole picture (every group sent)
u16 0
u32 length    the bytes after this 8-byte header; always even, so every packet starts word-aligned
```

| Type | Body |
|---|---|
| `H` (first, once) | u16 version 1, u16 format (1 mono, 2 st2, 4 st4, 6 f6, 8 f8, 16 tc16, 108 c8), u16 w, u16 h, u16 fps x 100, u16 sound kind, u32 sound rate (Hz), u32 duration (ms, 0 live or unknown), u16 title length, the title: Latin-1 (what it lacks becomes `?`), or UTF-8 where the request asked `tenc=utf8` and the packet's flags have bit 0 set (decided 7 Dec 2026: Hebrew); the Atari turns either into its own characters (common's charset.c) and lays right-to-left text out with common's bidi.c; padded to even |
| `P` | u16 first pen, u16 count, then count x (R, G, B), 8 bits each; applies from the next `V` |
| `V` | u32 time (ms from `at`), u16 runs, then each run: u16 skip (groups from the last run's end, in row order), u16 count, count x group bytes: exactly vidbench's `.VID` frame, so `vidcopy.S` is the copy |
| `Q` | the codebook's frame (`vq=1`, st4, f6, f8, tc16; decided 12 Dec 2026, [FRAMESTUDY.md](FRAMESTUDY.md)): as `V`, but each run's groups a u16 each: under 0x8000 the book's group of that number, else 0x8000 \| N and the group's bytes, shown and put in the book as N (4096 groups of the screen's bytes). Flag 1 the whole picture, flag 2 the book cleared first (the first frame, and each 5 s of the video: EVideo keeps its pictures for a jump there). Played by common's `vid_frame_q`; an older Gateway ignores `vq` and sends `V` |
| `T` | the tiles' frame (decided 24 Dec 2026; st4, f6, f8; asked for by `tiles=1`, the Gateway answering with `T` only where its gauge says tiles; else `V`/`Q`): the picture as 8 x 8 tiles, in a book of 2048 that both ends keep. u32 time, u16 n, then n new tiles, each u16 book number and the tile's bytes (8 rows, each the row's plane bytes, plane 0 first: 8 x planes bytes); then for each column of tiles, left to right, and in it for each chunk of 32 tile rows, a u32 mask (the top bit the chunk's first row, set: unchanged) and a u16 book number for each clear bit, in row order. Flag 1 the whole picture (every bit clear), flag 2 the book cleared first (the first frame, a new palette, each 5 s as `Q`). Played by common's `vid_frame_t` (a tile's row is one byte a plane, put with MOVEP); the screen's rows the tile covers are replaced, as the groups'. The new tiles are put in the book first |
| `A` | u32 time (ms from `at`), then the samples as the head says, ready for the DMA (7): each packet follows the one before it with no gap, in time order with the frames |
| `W` | u16 per mille or 0xFFFF, then a short text: the Gateway's Working phase (fetching, converting), before the first `V` |
| `E` (last) | u16 0 the video ended, 1 an error, then a line of text; the Gateway then closes |

Packets come in time order; sound runs ahead of the picture by the lead (3.4). The Atari skips a packet type it
doesn't know, by its length, so the format can grow (no compatibility code meanwhile: guidelines, top).

### 3.3 Formats

A group is 16 pixels, whatever the format, so one copy loop serves them all (`vidcopy.S`, the shift giving
the group's bytes).

| `fmt` | Screen | Group bytes | Pens |
|---|---|---|---|
| `mono` | ST high, TT and Falcon mono, any 1-plane screen | 2 | a set bit is black |
| `st2` | ST medium (2 interleaved planes) | 4 | 4: the screen's own, or set while playing (D2) |
| `st4` | ST low, TT medium, Falcon 16 colours (4 interleaved planes) | 8 | 16: as `st2` (D2) |
| `f6` | 256 colours, interleaved (Falcon, TT low) | 12, written into an 8-plane group with planes 6 and 7 set | 64: pens 192-255, the family's picture pens (guidelines 5.2, `picpens.c`) |
| `f8` | 256 colours, the whole palette | 16 | 256 (only full screen, D2) |
| `tc16` | Falcon true colour | 32 | none: RGB565 |
| `c8`, `c16` | a graphics card's packed pixels (CT63's Radeon, FireBee's, V4SA's SAGA), as NVDI/EdDI's `vq_scrninfo` describes | 16, 32 | 64 pens 192-255 / none |

`f6` is new beside vidbench's formats (its copy writes six words, then two of all ones: a variant of
`vidcopy.S`'s loop, as 12 is no power of two): on a 256-colour screen the video takes the family's 64 picture pens
and leaves the desktop's colours alone, and sends 12 bytes a group instead of 16 (a quarter less than `f8`).
The palette is the clip's own, chosen by the Gateway over the first seconds and sent again (`P`) only when the
picture has changed so much that it no longer fits (a scene change, with a whole picture after it).

### 3.4 Pacing, and what happens when the network can't keep up

- The Gateway sends the first two seconds as fast as the link takes them (the preroll), then in real time.
- It encodes each frame against what the Atari has been sent, not against the source; so when the socket
  won't take a frame within its time, the frame is **left out** and the next one carries the change: the
  picture stays right, the frame rate drops. The Atari never drops a frame (it has to show every delta).
- `kbs` caps the rate: the Gateway raises the delta threshold (8, then 12, 16...) and then halves the frame
  rate before it goes over it. `kbs` defaults to what the preroll measured.
- The sound is never left out: it goes first, and the picture's frames give way to it.
- A network that stays short (decided 17 Dec 2026): the Gateway keeps more frames and accepts some smearing,
  as it does; it doesn't drop frames to keep each picture clean. A band of the picture is sent again each
  frame, changed or not, so that a trail left by the cut-off is gone within a couple of seconds (1.0).
- A network with room (decided 19 Dec 2026, videogate 1.10): the picture's quality follows the link. A stream
  starts at the finest change threshold (2, the format's own being 8) and steps down, as it always has, where
  the time ahead of the picture falls, and up again where the link has room: at 240x144, 12.5 frames a second
  the format's own 8 left 9-13% of the pixels off the exact reduction, as patches and lines in motion, with
  the link idle; 2 halves that for about 30% more bytes.
- A palette for each scene (decided 23 Dec 2026, videogate 1.11, FRAMESTUDY.md 7.3): for the formats with a
  palette (st2, st4, f6, f8, c8; not with `pal=`, not grey or black and white) the Gateway reads the next 2 s
  ahead, and hands aeravid a sample of up to 12 of its frames (`W`) before them. The first window is the
  stream's palette (not one dark first frame's); a later one is put in only where it is 25% nearer the window
  (the 4 x 4 cells' mean difference) than the palette in use: a `P` packet, then the next frame whole with the
  book cleared. The Atari applies the first `P` as it comes and the later ones where they are played (they wait
  in memory as markers); each kept picture holds the palette it was shown in, so a jump back, and a saved
  file's K packets (a `P` before each), go back to its colours. A Gateway before 1.11 sends one `P`: as before.
- Would 8x8 tiles serve this film (decided 24 Dec 2026, videogate 1.12): a gauge, report only (the Atari has no
  tiles yet). aeravid keeps the stream's first 40 frames and, in a niced child process (about 1 s of a PC's
  processor, once a stream), codes them as 16 x 1 groups (a book of 4096, threshold 8) and as 8 x 8 tiles (a
  book of 2048, thresholds 4 to 14), the study's models. The tiles' bytes at the groups' error are found
  between the tiles' points: 15% fewer or better is "tiles", 5% more or worse "groups", between "marginal";
  "unsure" where the groups' error lies outside the tiles' points. The line goes in the Gateway's log
  ("8x8 tiles gauge: ..."), never to the Atari. It agrees with the study on its cases: st4 favours tiles
  (0.57 and 0.78 of the groups' bytes), f8 at the highest quality does not (1.02, 0.91).
- The tiles in the stream (decided 24 Dec 2026, videogate 1.12): `tiles=1` (Settings > Picture > Frames: Tiles on the Atari, decided 25 Dec 2026, default Original; Frames: Original,
  Codebook, Tiles; Tiles asks for the codebook's frames too, where the gauge says no) asks for T frames for st4, f6 and f8. aeravid `--tiles auto` starts as
  V (or Q), runs the gauge on the first 40 frames and again each 24 s, and goes over to T where the verdict says
  tiles, back where it says anything else: each way a whole picture with the book cleared (flags 1 and 2), so the
  Atari's screen and book are right at the switch. The tiles' threshold is the gauge's equal-error ratio of the
  groups' (0.65 to 0.8). The picture's height is a multiple of 8 for it (a 16:9 picture's 90 becomes 88). A frame
  asking for the book cleared (each 5 s) clears it too. An older Gateway ignores `tiles` and sends V.
- Pause: the Atari stops reading; TCP holds the Gateway; after 10 minutes paused the Gateway closes, and the
  Atari resumes with a new `/play` at the time it stopped.
- One encoder runs a stream; `--jobs` (2) streams at once; ffmpeg and the encoder at a low priority, with
  `--memory`, as radiogate.

### 3.5 What runs on the AERA Gateway

- **yt-dlp** finds the streams (the lowest that's at least the asked size), **ffmpeg** decodes, scales to
  `w` x `h` (with the pixel aspect of the Atari's mode), and dithers: `paletteuse=dither=bayer` (the same
  ordered dither as videnc.py) for the palette formats, a Bayer step before RGB565, a threshold for mono.
- In `f6` and `c8` the palette's last pen, 255, is black: TOS's VDI shows hardware register 255 as its pen 1, so it
  can't be set; the median cut chooses the other 63. In the video's own 16 colours (`st4`) the first pen is
  white and the last black (the screen's VDI pens 0 and 1, the strip's black and white while the video holds
  the pens); the median cut chooses the other 14. `st2` can't spare two of its 4: its pens go lightest first,
  darkest last.
- **`aeravid`**, a small C program built on the Gateway's machine from `video/aeravid.c` as aerapens and aerapdf are (gcc and
  make, which the Gateway already installs for `web` and `pdf`): it reads ffmpeg's raw frames and does what
  standard Python is too slow for at 12.5 fps (64 000 pixels a frame): the planes, the groups, the
  threshold's error against what was sent, the runs. Its output is the stream's `V` packets, checked byte for
  byte against videnc.py's on the same frames (8).
- **videogate.py** (standard Python): the requests, aeragate's rules, yt-dlp, the pipes, the sound (ffmpeg
  makes it in the asked form), the pacing, the packets.
- Packages: yt-dlp and ffmpeg, decided 5 Dec 2026. How yt-dlp is kept current (YouTube breaks old versions
  within weeks; Debian's package is months old) and the JavaScript runtime it now needs for YouTube are
  decided 5 Dec 2026: yt-dlp's standalone ARM build at `/opt/videogate/bin/yt-dlp`, kept current by a daily
  `yt-dlp -U` timer (no Gateway release for it), and Deno, installed by `install video`, for YouTube.
  AERA-Gateway writes the install recipe; videogate.py counts on both.

## 4. The player on the Atari

- **One program, `evideo.prg`, 68000 code**, for every machine (guidelines 7.4's pattern): the Gateway route
  in the program, the Direct route in overlays loaded only when chosen: `VDEC.OVL` (FFmpeg's H.264 and AAC,
  68060/68080 code; `VDECFB.OVL` for the FireBee's ColdFire) and the family's `TLS.OVL` / `TLSFB.OVL` for
  HTTPS. An ST never loads them. No accessory: a player wants the machine's memory (D6).
- **The window:** a family main window (WINDOWS.md), the picture at the top of its work area, a strip of
  controls under it: EPlay's own, through common's `transport.c` (D1 and the first build's decision:
  Previous, 10 s back, Play/Pause, 10 s forward, Next, the position bar and times, the volume), at EPlay's
  bar's height (4 character rows and 4 pixels); on 256 colours in pens below 192 (`TPC_PIC`), black and
  white on 16 and 4 colours (`TPC_MONO`), the info line (time, duration, the phase: guideline 7.3's three phases while the Gateway fetches). Drawn as
  vidbench draws, straight into the screen, when the window is on top and its rectangle list is the whole
  work area; otherwise into an off-screen copy in the screen's format and out through the rectangle list
  with `vro_cpyfm`. The off-screen copy is kept always, so a redraw never asks the Gateway again.
- **The turns while it plays** (the guidelines' Speed: a job's turns 100 ms on a 68000, 50 on a 68030): each
  turn between event calls is bounded by the family's slice of background work (`bgwork.h`: 80 ms, 40 ms
  by the `_CPU` cookie). The frames due first, each only where the last one's time still fits; then the
  network's reads while the slowest lately still fits, a read never left out of two turns running; the
  second's time on the info line and the strip a turn of its own. The event wait is 0 while the stream
  comes.
- **The ring:** the packets go from the network into a ring (ST-1: 128 KB; 4 MB and more: 512 KB), so the
  copy to the screen never waits for STinG and STinG never waits for the screen. The sound's DMA reads its
  own ring (7) and is the clock: a frame is shown when the sound has reached its time (no sound: the 200 Hz
  clock).
- **Keys** (proposed; open, D1, with the mock-ups): Space pause, Left/Right 10 s back and on (a new
  `/play`), Clr/Home stop (as EPlay, D53), Esc stop, ^O open a file (Direct), ^U open an address.
- **Untrusted input:** every count and length in the stream is checked against the head and the window
  (a run past the picture, a palette past 256, a sound packet past the ring): host tests under ASan and a
  fuzz target (guidelines 7.1).

## 5. The settings

Decided 5 Dec 2026: the user sets the picture's size, colours, frame rate and sound, and the route. Built with
common's `settings.c` engine (guidelines 6.1); the page names, words and defaults are **open** (D1), with
the mock-ups. Proposed:

- **Picture:** Size (a pop-up: Auto, 160x96, 240x144, 320x200, 480x300 (decided 10 Dec 2026), 640x400 where the screen has it); Colours
  (The screen's / Grey / Black and white); Frame rate (Auto, 6.25, 10, 12.5, 25).
  "Auto" picks the largest size and rate that fit what the video measured as it played (below, Auto).
- **Sound:** Sound (Off / On); Quality (a pop-up of what the machine plays: 8-bit mono 12.5 kHz up to 16-bit
  stereo 49 kHz).
- **Gateway:** the route, Through the Gateway / Direct (decoded on this Atari), Direct greyed on a machine
  that can't (a 68000, a 68030); under it the Gateway's Address and Port (8780).

The family's Gateway page has the tick "Direct connection: TLS on this Atari"; EVideo's Direct means more
(fetch and decode here), so its words differ (D1).

## 6. The machines

| Machine | Route | Screen format | Sound | What to expect (12.5 fps, network to be measured) |
|---|---|---|---|---|
| ST, ST-1 | Gateway | `mono` (high), `st2` (medium), `st4` (low) | none at first (D7) | mono 320x200; colour 160x96 |
| STE | Gateway | as the ST | 8-bit DMA | as the ST, with sound |
| TT | Gateway | `st4`, `f6`, `mono` | 8-bit DMA | 160x96 colour; 320x200 at a lower rate |
| Falcon, stock | Gateway | `st4`, `f6`, `tc16` | 16-bit DMA | 160x96 colour; 320x200 at a lower rate |
| Falcon, accelerated | Gateway | as the Falcon | 16-bit, the FDI | the network decides, not the CPU |
| CT63 | Gateway, Direct | its graphics card: `c8`, `c16`; the Falcon's modes | the Falcon's | Direct: 144p |
| FireBee | Gateway, Direct | its modes: `c8`, `c16`, the Falcon's | XBIOS (EPlay's FireBee path) | Direct: 144p, 240p with corners cut |
| V4SA | Gateway, Direct | SAGA: `c8`, `c16` | its own | Direct: 144p, likely 240p |

The program is judged on the stock machines (guidelines, Speed): the ST and the stock Falcon must play the
Gateway's stream at the chosen rate with GEM still answering. The fast machines' networks (CT63's,
FireBee's, V4SA's) are unmeasured; their rate decides what the Gateway route gives them.

## 7. Sound

- Played as the machine's hardware takes it, made so by ffmpeg on the AERA Gateway: the STE's and TT's 8-bit DMA
  (signed, mono or stereo, 12 517 or 25 033 Hz), the Falcon's 16-bit DMA (stereo, 12 292, 24 585 or 49 170
  Hz), the FireBee's XBIOS. Its cost on the network: 8-bit mono at 12.5 kHz is 12 KB/s; 16-bit stereo at
  24.6 kHz is 96 KB/s, more than the picture (D7).
- **EPlay's playback code, through `common/`** (decided 5 Dec 2026; never copied): its `snd.c` (the matrix,
  Locksnd, the 8-bit DMA, putting everything back), `sndfb.c` (the XBIOS path), `feed.c` (Timer A's tick
  refilling the ring while GEM is busy) and `ym.c`. Which of these move to `common/`, and in what form, is the
  hub's question first (10, Q1). EVideo needs from them: take the sound (or hear "busy"), a ring it writes
  ahead of the DMA, the DMA's position as the clock, and give everything back (guidelines 5.13).
- The plain ST has only the YM: a sample through its volumes costs a large share of an 8 MHz 68000 at 8 kHz.
  Measured before it is offered (D7).
- **12-bit and Compact (0.9; 12-bit on every Falcon, decided 9 Dec 2026):** 8-bit linear sound
  hisses on music at its usual level (29 dB on a music clip at 12.3 kHz). videogate's `p12m`/`p12s`
  send 12 bits, two samples in three bytes (53 dB, 18 KB/s mono), and `m8m`/`m8s` G.711 u-law, a byte
  a sample (37 dB, 12 KB/s; common's `g711.c`); the Atari unpacks or expands them into its 16-bit
  ring. 12-bit mono at 12.5 kHz is the default wherever 16-bit plays; the ST, STE and TT keep 8-bit
  mono. An older Gateway's 400 is asked again with `s16s`. On the stock Falcon the speed rig
  measures 12-bit as 0.8 measured its sound (playing turns 55-60 ms, Pause 40). A first build was
  slower there (playing turns 155-175 ms): the refill pause held the sound with `snd_pause`, which
  turns the DMA's ring round (98 KB at 16-bit stereo, about 100 ms of a stock Falcon's), at every
  hold. The hold now only stops writing: the DMA plays what is in the ring, then the tick's
  silence, which the sound's clock doesn't count, so the clock stands by itself.
- **Built (0.4):**
  - **The Gateway:** `snd=s8m|s8s|s16s|u8m@RATE` (6000-50066 Hz). yt-dlp is asked for the picture
    and the sound (`bv*+ba`); the sound comes from its own stream (`requested_formats`) or the
    picture's, and silence is sent where a video has none, so the Atari's clock is always fed.
    ffmpeg makes it on a second output (a pipe of its own, read by a thread). The `A` packets go in
    time order with the frames, each frame's sound before it as far as ffmpeg has made it, every
    frame of the sound from `at` with no gap, never left out.
  - **The Atari:** ui/vsound.c on common's snd layer (`snd_open_raw`, the ring in the DMA's form,
    two seconds of it, 128 KB at most). The `A` packets are kept in memory with the frames
    (vidcache). The sound reads them with a place of its own, ahead of the frames', so the stream
    needn't carry the sound ahead of the picture.
  - **The clock:** the DMA's place less the tick's silence (`snd_played - snd_silent`). Where the
    ring runs short (the network, a menu held), the tick (Timer A, 250 Hz; GEM's turns on the
    XBIOS's sound alone) plays silence, and the picture waits with the sound. The first frame
    waits for half a second of the video in memory. Once all the sound is written, the 200 Hz
    clock takes over to the end, since silence would hold the clock a tenth of a second short.
  - **Taking the sound:** only while a video plays. It is given back while paused (another
    program having it at the resume: on without sound, said once). A jump closes the sound, and
    it starts again at the first frame shown, from the `A` packet that holds its time.
  - **Settings, Sound:** as the mock-up, the Quality from what the machine plays (8-bit mono and
    stereo at its nearest to 12.5 and 25 kHz; 16-bit stereo at 12.5, 25 and 49 kHz on a Falcon);
    INF `SOUND=`, `QUALITY=`.
  - **The volume:** the strip's, common's (sndvol.c, EPlay's steps). The hardware takes its share
    (the STE's LMC1992); the rest goes on the samples as they are written (snd_scale), and there the
    ring holds at most half a second ahead, so a new volume is heard within it. INF `VOLUME=`.
  - **However EVideo ends:** common's term.c (`term_install` at the start). Its terminate handler
    puts the tick and the sound away after a crash or a MiNT signal.
  - **The FireBee:** its XBIOS raw ring takes only 49,170 Hz, so about 192 KB/s of sound there.
    Decided with the hub, 6 Dec 2026: lived with for 0.4 (the FireBee's network has the room);
    resampling on the Atari only if a FireBee tester reports a problem.
- **The sound on the Falcon's DSP: not done** (decided 15 Dec 2026). Measured first in Hatari
  (Falcon-4:256, the test card at 160 x 96 and 12.5 frames a second, 12-bit mono, volume 8): the unpacking loop is about 70% of the
  sound's time, and its cost is the 68030 writing each frame, four bytes in the DMA's form, into ST
  RAM. In the synchronous mode common's matrix routes use, the DMA gives the DSP one frame for each
  frame it sends on, so the 68030 would write the same bytes; only the table's read would move, an
  estimated 1-2% of the processor, against a new DSP program in `common/`. A loop with half the
  write instructions (a long a mono frame) measured no change either.

## 8. Tests

- `make test` (host): the stream's parser and the copy (C, built for the host) against packets made by
  `aeravid` and by vidbench's videnc.py, the screen's sum compared as vidbench does; every bad count and
  length refused; ASan; a fuzz target and its `found/` replayed. videogate's tests with a stand-in yt-dlp
  and real ffmpeg (as test_radiogate.py), the HTTP errors, aeragate's rules.
- A real Falcon (TOS 4.04, NVDI, an accelerated 68030): each release before and after it is out, and in
  daily use there. The emulated machines add the ones nobody here owns (guidelines 1.6).
- The corpus (docs/CORPUS.md): real films as the Gateway and Direct serve them, beside the test card
  (guidelines 1.7).
- Hatari rigs (`common/tools/machines.py`): the player against a stand-in videogate on `ST:mono`,
  `ST-1:mono`, `STE`, `Falcon-4:16`, `Falcon-4:256` (f6, NVDI), `Falcon:65536`, `TT:ttmed`, the FireBee
  stand-in; the window obscured and uncovered mid-play (the redraw path); the sound's lock held by a stand-in
  (busy means silent). The speed rows: frames shown against frames sent, and GEM's answer time while playing.
- The regression gate's core six (TEST-MATRIX.md) from the first release.
- Direct: the overlay's decoder under QEMU (`-cpu m68060`, `cfv4e`) against FFmpeg's own output on the host,
  frame for frame.

## 9. The phase plan

Each phase starts once it is approved (guidelines, Who decides what); each ends with a phase report.

| Phase | What | Ends with |
|---|---|---|
| 0.1 | this design; the repo; the mock-ups | decisions D1-D7 |
| 0.2 | the Gateway route, picture only: videogate (`/version`, `/info`, `/play`), `aeravid`, the player in a window on every machine and screen format, Settings' Picture and Gateway pages, an address typed in | videogate handed to AERA-Gateway; EVideo 0.2 released after the Gateway's release |
| 0.3 | sound: EPlay's code from `common/`, the DMA as the clock, Settings' Sound page | 0.3 released |
| 0.4 | pause and seeking, Auto from the measured rate, and what D3 and D4 decide (search, saving to disk) | 0.4 released |
| 0.5 | Direct on CT63, FireBee and V4SA: VDEC.OVL at 144p, MP4 files and HTTP(S) addresses, the graphics cards' formats | 0.5 released |
| 0.6 | 240p where it keeps up (FireBee with corners cut, V4SA) | 1.0 proposed |

## 10. Decisions and questions

**Picture and sound** (decided 24 Dec 2026, on [PROPOSAL-PICTURE-AND-SOUND.md](PROPOSAL-PICTURE-AND-SOUND.md)): the
palette per scene (videogate 1.11) goes in; the 8x8 tiles go in after it, behind a setting, the Gateway's gauge
(3.4) saying where they suit; the sound keeps the 12-bit as its default, with no 8-bit direct step. The palette
and the tiles ship as one body of work (a feature ships whole), through the gate and the hub's family check.
The setting (decided 25 Dec 2026): Settings > Picture > Frames, a third radio beside Original and Codebook, **Tiles**,
the default staying Original. Tiles asks for the codebook's frames too, where the gauge says tiles don't serve. The INF
key is CODEBOOK=2 (1.3's TILES=1 is read as the same).

**Decisions** (6 Dec 2026; the mock-ups they were taken on: `docs/mockups/`, Hatari shots of EPlay's window and
the family's Settings dialog, changed; a throwaway copy, never released):
- **D1** The window: **the picture at the top, a slim strip of controls under it** (one row: Play/Pause, 10 s
  back and on, the position bar with its times, the volume; the title in the window's title only, no thumbnail,
  no badges). The menus and the Settings pages Picture, Sound and Gateway as in the mock-ups. The strip is
  shown again in Hatari with 0.2's first build.
- **D2** On 16- and 4-colour screens the video takes the screen's pens while its window is on top: the tick "The
  video's own colours", on by default; the screen's colours back the moment it isn't on top. `f8` (all 256
  pens) is not used: `f6` (pens 192-255) on 256-colour screens.
- **D3** An address typed or pasted in 0.2; File > Find video... (a search through the Gateway, as EPlay's Find
  station) in 0.4. Direct plays MP4 files and plain MP4 links; YouTube only through the Gateway.
- **D4** File > Save to disk... in 0.4: the Gateway's stream written to a file and played from the disk.
- **D5** yt-dlp on the Gateway (3.5).
- **D6** A program only, `evideo.prg`; no accessory.
- **D7** No sound on a plain ST for now (its YM measured later); 8-bit mono at 12.5 kHz the default elsewhere.
- **The first build** (decided 6 Dec 2026, on its Hatari shots, `docs/mockups/0.2`): the strip a little taller
  with EPlay's own controls (its Play/Pause, its 10 s buttons, its position bar and volume), so the user
  feels at home; the icon the film strip, refined in 256 colours; the About box's line "Videos on every
  Atari, just press play" (no network words in it); Auto in colour 160 x 96 at 12.5 frames a second until
  0.4 measures the link.
- **The strip's colours, and 0.2's release** (decided 6 Dec 2026): EPlay's controls in EPlay's colours on 256
  colours and true colour, and as EPlay's monochrome bar (black and white) on 16- and 4-colour screens, where
  the video holds the pens; 0.2 waits for EPlay's controls in common/ before it goes out.
- **The Performance window** (decided 6 Dec 2026): as EPlay's (its meters with a 10 s peak), in a regular view
  and a small one (one line; a click switches, and the INF keeps which), with the processor's share in EVideo's turns, the frames a second shown against the video's and
  those late, the video ready ahead (seconds, the cyan bar), and the picture's size and colours with the
  network's rate. Its mock-up (docs/mockups/0.4-performance, from EPlay's real window) approved as shown
  (6 Dec 2026); its engine is common/ui/loadwin.c (AERA-Atari 332ef189), EVideo's rows ui/perfwin.c.
  Built (0.4): under View > Performance, as EPlay's (EVideo's menu bar gains View for it); the INF's
  LOADWINDOW=x,y,open,one line as EPlay's. The processor's share counts EVideo's work (reads that
  brought data, the packets taken into memory, the frames drawn, the second's line), not a read that
  found nothing: while the stream comes the turns follow each other with no wait. A look is drawn in
  three turns (the processor; the frames; the bars and the footer): in one, an 8 MHz ST's turn was
  110-160 ms, over the guidelines' 100.
- **The video kept in memory** (decided 6 Dec 2026, in 0.4 with the Performance window and sound): the stream as
  it comes is kept, in TT RAM where there is some, with a whole picture every few seconds, so that 10 s back
  and any jump to a part already come are at once (the nearest whole picture, then the frames from it); a
  video come whole plays as if it were on the disk. On a machine of 4 MB the last minute or two are kept,
  and a jump before them asks the Gateway again. A jump keeps the picture on the screen and the position
  and length shown, never a black picture and counters at 0 (a fault of 0.3). The cache is EVideo's own
  (src/vidcache.c: a byte store of chunks, TT RAM else ST RAM through common's bigbuf.h, kept apart from the
  index of whole pictures), takes a share of the free memory, never all, and gives it back when another job is
  refused some. The Performance window shows it in a row of its own ("Kept": a bar, the time kept of the
  video's and the memory it takes; decided 6 Dec 2026).
- **Files and the Library** (decided 6 Dec 2026, in 0.4): File > Save As... writes the video as it came to the
  disk, in EVideo's own form (the stream's packets: the picture, and the sound once there is sound); File >
  Open... opens such a file from a disk and plays it without the Gateway; File > Open URL... is the address
  (Open address... until 0.3). The library of videos is Jellyfin's (decided 6 Dec 2026, AERA-Atari
  `standards/LIBRARY.md`, in place of a video kind in EPDF's Library): the family's one library browser,
  shared with EPlay through `common/` (`medialib.h`, `libjf.c`, `ui/libwin.c`), showing videos; a video
  chosen there is streamed by videogate from Jellyfin beside the AERA Gateway (3.1), whatever its kind and quality, made
  smaller to fit the machine as an address's video is, from where the user stopped.

- **The library, built (0.4):** common's medialib, libjf, libwin and libgem (EPlay's, made the family's:
  AERA-Atari f015b37f, e9861d2c), linked into evideo.prg (no overlay); ui/vlib.c its host. File >
  Library... (Shift+^L, EPlay's); Settings' Library page as EPlay's without its MP3 rate; the INF's
  LIBRARY, LIBSERVER, LIBUSER, LIBUID, LIBKEY, LIBDEVICE, LIBVIEW and LIBWINDOW (EPlay's keys).
  - **The tabs** are a table in vlib.c: Continue watching, Movies, Shows (decided 7 Dec 2026), and the
    rows' words "played" and "part played", as EPlay's (decided 7 Dec 2026).
  - **One video at a time** (libwin's list 0): no Add, a season only opens, one episode handed over.
  - **Played** by its line ("jellyfin:<id>") from its resume_ms (from the start once watched): the
    Gateway asked jf=ID&key=KEY, the key masked in evideo.log and in no address to Jellyfin.
  - **The video's window comes on top** once a video is chosen: the library's window, as large as the
    desk, would hide it.
  - **Where it stopped** goes back to Jellyfin (medialib's report) when the video is stopped, another
    is played, or EVideo quits; watched to its end, it is marked played. A jump in it reports nothing.
  - While the window's requests wait, only the sound is fed from memory (player_feed): no network read,
    no alert, no drawing inside them.
  - evideo.prg grows from 229 KB to 345 KB (the pictures' PNG and JPEG decoders, HTTP, JSON, the window).
  - The rig: tests/hatari/library.py, with a stand-in Jellyfin answering both the Atari's browsing and
    videogate's jf=.

- **The strip's two lines** (decided 7 Dec 2026): the controls stay in two lines (the buttons, then the
  times and the bar), as EPlay's. One line was looked at: the five buttons, the two times and the volume
  need about 326 px before any bar, more than EVideo's usual 320 px window.
- **Auto** (decided 7 Dec 2026): it climbs step by step, each change joined without a gap.
  - **Measured** each step: after 3 s of playing, 6 s of the processor's time (its part that grows with
    the picture apart: the frames drawn and the stream taken into memory; the network's calls are a
    call's cost, not the picture's), the frames shown against those due, those late, and the sound's
    underruns.
  - **A step** (src/autofit.c): up one size or one rate, the cheaper of the two that keeps the processor
    at 95 % or under (the processor used to the full, decided 10 Dec 2026; 70 before); down at once, the
    smaller cut, when it is too much (a tenth of the frames late or not shown, or the sound short even
    once; the processor busy alone is not, decided 10 Dec 2026); never back up to a step that was too much in
    this video. With neither up nor down, it stays: the best for this video.
  - **The join:** the new size and rate are asked of the Gateway from the next frame's time on, while
    what is in memory plays on; the new stream's head and palette wait in memory and take over where
    playing reaches them (vidcache's vc_floor: nothing before a join is a place to jump to, its pictures
    another size). A gap only where the Gateway takes longer than what is in memory.
  - **Kept:** the step in the INF (AUTO=size,fps), written when the video stops or ends and at quit; the
    next video starts there.
  - The info line shows the size and rate playing ("Auto: 320 x 200, 25 frames a second"; decided 7 Dec
    2026), not the time, which is the strip's.
  - Its measuring is a few counters added to each turn and a decision every 9 s.
- **Too little memory to play** (decided 7 Dec 2026): when not even the first 64 KB of the video can be
  kept (a 1 MB ST with accessories), the alert "There isn't enough memory to play the video."

**For the hub:**
- **Q1** Done: the sound layer is in `common/` (common 6034355, AERA-Atari 7cb2583), with its matrix test
  `tests/snd` (RAWT.PRG, run.py); EVideo syncs it when 0.3 starts: `snd_take()` (ok, busy or none), `feed_start(ring, fill)`,
  `feed_clock()`, `snd_pos()`, `snd_give()`, the FireBee's `sndfb.c` and `ym.c`; for EVideo's stream:
  `snd_played()` (32-bit frames, the clock), `snd_formats()` and `snd_rate_list()` (what the Gateway is asked
  for), `snd_open_raw(rate, form, frames)` with `snd_raw_ptr`, `snd_room` and `snd_wrote` (the ring, filled
  in the DMA's own form), `snd_pause()` and `snd_resume()` (0: busy), `snd_quiet(lead)` with the
  `snd_underruns` and `snd_silent` counters (the stream's own position is `snd_played() - snd_silent`). Phase 0.3 is planned on
  that API; EVideo builds no sound until it is there.
- **Q2** Done: `common/atari/vidcopy.S` and `vidcopy.h` (common d3c213d). EVideo sends the `f6` variant as a
  patch against common with a `vid_frame` test per format against videnc.py's frames.
- **Q3** The NetUSBee's rate is still to come; EFTP's 75 KB/s is the planning figure. Auto measures the link
  itself, from the preroll's rate (3.4), not from a table of machines.
