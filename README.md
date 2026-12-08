# EVideo

<img src="docs/icon16.png" width="96" align="right" alt="EVideo icon: a strip of film with a play triangle in its frame">

Videos on every Atari, just press play: a video player for the Atari ST, STE, TT and Falcon, written
in C for GEM.

**Highlights**

- **Videos by their address:** YouTube's and most video sites', through the AERA Gateway.
- **Every Atari:** an 8 MHz ST in monochrome, the STE, the TT, the Falcon in 16 or 256 colours or
  true colour; one program for all of them.
- **The screen's own colours:** a picture dithered for the screen it plays on, and only what changed
  sent from one picture to the next.
- **With its sound** on the STE, TT, Falcon and FireBee, sent ready for the machine's own sound
  hardware: 8-bit mono at 12.5 kHz up to 16-bit stereo at 49 kHz.
- **Direct on the fast machines:** a CT63, a V4SA or a FireBee plays an MP4 from its disk or a web
  address itself, decoded on the Atari (H.264 and AAC), without the Gateway.
- **Pause, 10 s back and on, and a position bar** to go anywhere in the video.
- **Kept in memory as it comes** (TT RAM where there is some): a jump back plays at once; a video come
  whole can be saved to a disk and played again without the Gateway.
- **Your Jellyfin library:** Continue watching, Movies and Shows, each video played through the Gateway
  from where you stopped it, and where you stop told back to Jellyfin; the family's library window,
  shared with EPlay.
- **A Performance window, as EPlay's:** the processor's share, the frames shown, the video ready and
  the video kept, in a full view or one line.
- **Modern but Atari:** a GEM window, the family's Settings, help in EHypView or ST-Guide.

![EVideo on a Falcon in 256 colours: a test card playing](docs/mockups/0.2-strip/playing-falcon256.png)

## Getting started

Download the latest `evideo-x.y.zip` from **[Releases](../../releases/latest)** and unpack it. It
contains:

| File | What it is |
|---|---|
| `evideo.prg` | the program, for every ST, STE, TT and Falcon |
| `vdec.ovl` | Direct's decoder (H.264 and AAC), loaded on a CT63, a V4SA or a 68040 only while an MP4 plays |
| `tls.ovl`, `tls060.ovl`, `cacert.pem` | the family's TLS, for Direct's `https://` addresses (`tls060.ovl` a 68060's: the CT63) |
| `evideo.hyp`, `evideo.ref` | the help, for EHypView or ST-Guide |
| `icons/` | the desktop icons |

1. Copy `evideo.prg` into a folder of its own.
2. Start it, and give the Gateway's address in **Options > Settings..., Gateway**.
3. **File > Open URL...** (Shift+^O): paste a video's address and press Return. **Help** opens
   the guide.

**Needs:** TOS 1.04 or newer, MagiC, N.AES or XaAES; a screen 640 pixels wide; 1 MB; network:
STinG or MiNTnet.

**With STinG, set the Delay in `STING.CPX` to suit the machine:** 10 on a Falcon or TT, 25 to 50 on
an ST. STinG looks at the network card that often, so it sets how much of the video comes in.

## The Gateway

EVideo plays through **[AERA-Gateway](https://github.com/whomper/AERA-Gateway)**'s video service, a
small service on a Raspberry Pi: it fetches the video, makes each picture ready for the Atari's
screen and sends only what changed, so even an 8 MHz ST only copies it to the screen. Its README
has the setup (`aera-gateway install video`, port 8780). The fast machines (CT63, FireBee, V4SA) are
play MP4s without it, **Direct**: a file from the disk (File > Open...), or an `http://` or `https://` address
with Settings, Gateway, **Play through: Direct**, decoded on the Atari by `vdec.ovl` (FFmpeg's H.264
and AAC decoders, built in AERA-Atari's `common/vdecovl`). The FireBee's zip has its own, for its
ColdFire.

## Building

```sh
sudo apt install gcc-m68k-linux-gnu python3 ffmpeg   # Debian/Ubuntu; no MiNTLib needed
pip install numpy pillow                              # for make test's reference encoder
make            # binary/evideo.prg
make test       # the stream's reader and the Gateway's video service on this computer
make dist       # dist/evideo-x.y.zip, as on the Releases page (needs hcp, below)
make help HCP=/path/to/hcp   # evideo.hyp from docs/GUIDE.md (hcp: common/tools/build-hcp.sh)
```

`binary/` and `dist/` are what make builds; they are never committed. A release: `tools/bump.py`,
commit and push, then **Actions > Release > Run workflow** on `main` with what is new.

## Source

```
ui/         GEM: the window, the strip, Settings, the player
src/        the stream's reader (avs.c), also built for this computer in the tests
atari/      the platform layer
video/      the Gateway's video service: videogate.py and its encoder, aeravid.c
tests/      host tests (tests/host) and the Hatari rig (tests/hatari)
docs/       the design (DESIGN.md), the user guide (GUIDE.md) and pictures
```

## Tests

`make test` runs the stream's reader under AddressSanitizer against the encoder's streams and
damaged ones, the encoder against AERA-Atari's reference (byte for byte), and the video service with
a stand-in yt-dlp. `python3 tests/hatari/play.py WORK MACHINE [--ui]` plays a test card in Hatari
through the real service and the emulated network (ST:mono, Falcon-4:256, Falcon-4:16, TT:ttmed).
`python3 tests/hatari/direct.py WORK [--file] [--no-sound]` plays an MP4 Direct on the 68060
stand-in, over HTTP or from C:. `make PROFILE=20 build/atari-prof/evideo.prg`, then `python3 tests/hatari/speed.py WORK MACHINE` times
each of the user's actions against the family's speed limits (ST and Falcon-4: the stock machines).

## Licence

EVideo is free software: you can redistribute it and/or modify it under
the terms of the GNU General Public License as published by the Free
Software Foundation, either version 2 of the License, or (at your option)
any later version. It is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [COPYING](COPYING).

Copyright (C) 2026 AERA | Erez Yaary.

---

Part of **AERA** for Atari: [ECal](https://github.com/whomper/ECal) · [EContact](https://github.com/whomper/EContact) · [EMail](https://github.com/whomper/EMail) · [EFTP](https://github.com/whomper/EFTP) · [EHypView](https://github.com/whomper/EHypView) · [ClaudeST](https://github.com/whomper/ClaudeST) · [EWeb](https://github.com/whomper/EWeb) · [EUpdate](https://github.com/whomper/EUpdate) · [EPDF](https://github.com/whomper/EPDF) · [EPlay](https://github.com/whomper/EPlay) · [EVideo](https://github.com/whomper/EVideo) · 8-bit: [EDOS](https://github.com/whomper/EDOS) · [EFTP_XL](https://github.com/whomper/EFTP_XL) · Gateway: [AERA-Gateway](https://github.com/whomper/AERA-Gateway)
