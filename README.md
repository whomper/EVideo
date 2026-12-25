# EVideo

<img src="docs/icon16.png" width="96" align="right" alt="EVideo icon: a strip of film with a play triangle in its frame">

**Every video, on every Atari.**

EVideo is a video player for the Atari, with sound: videos from YouTube and most video sites, your
own films and series from Jellyfin, videos saved on your disk, and MP4s from the web. It plays on
everything from an 8 MHz ST in monochrome to a Falcon in true colour, and on the accelerated
machines: the CT60/CT63, the V4SA and the FireBee, which also play MP4s all by themselves.

**Highlights**

- **Video on an 8 MHz ST.** Paste a video's address, or pick one from your library: the AERA
  Gateway makes each picture ready for your screen, so even a stock ST plays it.
- **With its sound,** in step with the picture, on the STE, TT, Falcon and FireBee: from 8-bit
  mono up to 16-bit stereo.
- **Your own films and series from Jellyfin:** Continue watching, Movies and Shows, each starting
  where you stopped it, even if you stopped it on the TV.
- **The fast machines play by themselves.** A CT60/CT63, a V4SA or a FireBee decodes H.264 and AAC
  itself, from its disk or the web (`https://` too), without the Gateway.
- **Looks right on your screen:** monochrome on an SM124, 16 colours on an ST, 256 colours or true
  colour on a Falcon, a graphics card's 16, 24 or 32 bits; each picture made for that screen.
- **Colours chosen for each scene,** not once from a film's first picture: a dark opening no longer
  leaves the rest of the film with the wrong colours (with the AERA Gateway 2.10).
- **Auto plays the best your Atari can:** it finds the largest picture and the most frames a second
  your machine and network keep up with, and changes without a pause.
- **Back and on without waiting:** what has come stays in memory, so a jump back is instant, and a
  whole video can be saved to disk and watched again without the network.
- **Any language's titles:** Hebrew reads right to left, accents arrive whole.

![EVideo on a Falcon in 256 colours: Big Buck Bunny (CC BY 3.0, the Blender Foundation) through the Gateway at 480 x 300](docs/evideo.png)

## Getting started

Download the latest `evideo-x.y.zip` from **[Releases](../../releases/latest)** and unpack it
(the FireBee has its own zip, with the same names).

| File | What it is |
|---|---|
| `evideo.prg` | the program, for every ST, STE, TT and Falcon, and the CT60/CT63 and V4SA |
| `vdec.ovl` | the decoder for MP4s on the fast machines, loaded only while one plays |
| `tls.ovl`, `tls060.ovl`, `cacert.pem` | the family's TLS, for `https://` addresses played Direct |
| `evideo.hyp`, `evideo.ref` | the help, for EHypView or ST-Guide |
| `icons/` | the desktop icons |

1. Copy the files into a folder of their own.
2. Start `evideo.prg` and give the AERA Gateway's address in **Options > Settings..., Gateway**.
3. **File > Open URL...** (Shift+^O): paste a video's address and press Return. **Help** opens the guide.

**Needs:** TOS 1.04 or newer, MagiC, N.AES or XaAES; a screen 640 pixels wide; 1 MB; network:
STinG or MiNTnet. Playing MP4s Direct needs a 68040, 68060 or 68080 with its FPU (a CT60/CT63, a
V4SA), or a FireBee.

**With STinG, set the Delay in `STING.CPX` to suit the machine:** 10 on a Falcon or TT, 25 to 50 on
an ST.

## The Gateway

EVideo plays through the **[AERA Gateway](https://github.com/whomper/AERA-Gateway)**'s video service:
it fetches the video and sends each picture ready for the Atari's screen, only what changed, so the
Atari only copies it. The Gateway's page has the setup (`aera-gateway install video`, port 8780). The
fast machines also play MP4s **Direct**, without it: a file from the disk (File > Open...), or an
`http://` or `https://` address with Settings, Gateway, **Play through: Direct**.

## Building

    sudo apt install gcc-m68k-linux-gnu python3 ffmpeg   # Debian/Ubuntu; no MiNTLib needed
    pip install numpy pillow                              # for make test's reference encoder
    make            # binary/evideo.prg
    make test       # the stream's reader and the Gateway's video service on this computer
    make dist       # dist/evideo-x.y.zip, as on the Releases page

## Source

`ui/` GEM: the window, the strip, Settings, the player and Direct · `src/` the stream's reader ·
`atari/` the platform layer · `video/` the Gateway's video service · `tests/` host tests and the
Hatari and ARAnyM rigs · `docs/` the design, the guide and pictures.

## Tests

EVideo is tested on a real Falcon and in daily use there, and on the family's emulated machines (the
ST, STE, TT, a stock Falcon, a 68060 Falcon and the FireBee, in Hatari and ARAnyM). `make test` runs
the stream's reader under AddressSanitizer, the encoder against AERA-Atari's reference byte for byte,
and the video service with a stand-in yt-dlp. The rigs play a test card and real films (the corpus,
[docs/CORPUS.md](docs/CORPUS.md)) through the real service (`tests/hatari/play.py`) and an MP4 Direct
(`direct.py`), and time each action on the stock ST and Falcon (`speed.py`).

## Licence

GNU GPL 2 or later; see [COPYING](COPYING). Copyright (C) 2026 AERA | Erez Yaary.

---

Part of **AERA** for Atari: [ECal](https://github.com/whomper/ECal) · [EContact](https://github.com/whomper/EContact) · [EMail](https://github.com/whomper/EMail) · [EFTP](https://github.com/whomper/EFTP) · [EHypView](https://github.com/whomper/EHypView) · [ClaudeST](https://github.com/whomper/ClaudeST) · [EWeb](https://github.com/whomper/EWeb) · [EUpdate](https://github.com/whomper/EUpdate) · [EPDF](https://github.com/whomper/EPDF) · [EBackup](https://github.com/whomper/EBackup) · [EPlay](https://github.com/whomper/EPlay) · [EVideo](https://github.com/whomper/EVideo) · 8-bit: [EDOS](https://github.com/whomper/EDOS) · [EFTP_XL](https://github.com/whomper/EFTP_XL) · Gateway: [AERA-Gateway](https://github.com/whomper/AERA-Gateway)
