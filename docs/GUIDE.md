# EVideo - user guide

EVideo plays videos on every Atari with a screen 640 pixels wide: the ST and STE in monochrome or
medium resolution, the TT, the Falcon in 16 or 256 colours or true colour. Give it a video's
address, from YouTube or most video sites, and it plays in a window, the picture in the screen's own
colours.

## Getting started

| File | What it is |
|---|---|
| `evideo.prg` | the program, for every ST, STE, TT and Falcon |
| `evideo.hyp`, `evideo.ref` | this guide, for EHypView or ST-Guide |
| `icons/` | the desktop icons: `evideo.rsc` (`evideonv.rsc` under NVDI with its own palette), or `evideo.icn` and `evideomk.icn` |

- **Install:** copy `evideo.prg` into a folder of its own, such as `C:\EVIDEO\`. It keeps its
  settings (`evideo.inf`) beside itself.
- **This guide:** copy `evideo.hyp` and `evideo.ref` into `C:\GUIDES\`, or beside `evideo.prg`.
  **Help** in EVideo opens it in EHypView or ST-Guide.
- **The Gateway:** EVideo plays through the Gateway's video service. Give its address in
  **Options > Settings..., Gateway** (see [[The Gateway]]).
- **Play something:** choose **File > Open URL...** (Shift+^O), type or paste the video's
  address and press Return. The picture comes after a few seconds: the Gateway fetches the video
  first.

**Needs:** TOS 1.04 or newer, MagiC, N.AES or XaAES; a screen 640 pixels wide (ST high or medium,
TT medium or high, any Falcon mode 640 wide); 1 MB of memory; a network: STinG or MiNTnet, with a
NetUSBee, an EtherNEC or a serial line.

**With STinG, set the Delay in `STING.CPX` to suit the machine:** 10 on a Falcon or TT, 25 to 50 on
an ST. STinG looks at the network card that often, and a video needs every byte it can bring.

## What EVideo does

- **Plays a video by its address:** YouTube's, and those of the other sites the Gateway knows, or a
  link to an MP4 file.
- **The picture in the screen's own colours:** in monochrome, black and white dots; in 4 and 16
  colours, the video's own colours while its window is on top (or the screen's, as Settings say);
  in 256 colours the video's 64 colours beside the desktop's own; in true colour, true colour.
- **With its sound** on an STE, a TT, a Falcon and a FireBee, as the machine plays it (8-bit mono
  at 12.5 kHz unless Settings say otherwise). A plain ST plays the picture only.
- **Pause, and go back or on:** Space pauses and plays on; the Left and Right keys, and the two
  buttons beside Play, go 10 seconds back and on; a click on the position bar goes there, and the
  bar held follows the pointer, its time with it, until it is let go (as EPlay's). The + and - keys
  set the volume a step at a time.
- **Hebrew:** titles and the library's names in Hebrew read right to left, in the window's title and
  in the library's rows.
- **The picture's size and smoothness:** Settings choose them, or leave them to EVideo ("Auto"). Auto
  measures the video as it plays and climbs a step at a time, a larger picture or more frames a second,
  while the processor stays at about 70 % or under, every frame comes on time and the sound stays
  whole; it steps back at once when it is too much. Each step joins without a pause: the video plays on
  from what has come while the next comes. The window's info line shows the size and rate playing.
  The next video starts at the step Auto reached.

## Windows and menus

EVideo's window holds the picture at the top, and under it a strip of controls. View > Performance
opens a second, small one (see [[The Performance window]]).

- **The info line** under the window's title says what EVideo is doing: "The Gateway is fetching
  the video...", "Playing: 0:42 of 12:14", "Paused.", "The end."
- **The strip:** the same controls as EPlay's: Play/Pause in the middle, the 10 s buttons either side of
  it (10 seconds back and on), Previous and Next further out (dim: they wait for a list of videos); under
  them the time played, the position bar (click on it to go there) and the video's length; the volume on
  the right: press on it, or drag along it, for the sound's volume (from silent to full; EVideo keeps it
  for the next time).
- **File:** Open... (^O) a video saved by EVideo; Open URL... (Shift+^O) a video's address; Library...
  (Shift+^L) your Jellyfin's videos (see [[The library]]); Save as...
  (Shift+^S) the video played, once all of it is in memory (see [[Saving a video]]); Quit (^Q).
- **View:** Performance, the window of how EVideo keeps up.
- **Play:** Play/Pause (Space), Stop (Clr Home), 10 s back (Left), 10 s on (Right).
- **Options:** Settings... (^,); Write a log.
- **Help:** EVideo help (Help), this guide; Keys...

## The library

**File > Library...** (Shift+^L) shows the videos of your **Jellyfin** server: **Continue watching**
(what you stopped part way, the latest first), **Movies** and **Shows** (a series, its seasons, their
episodes). Down and Up pick a row, Return or a double click opens a series or a season and plays a film
or an episode; Find narrows the rows to the names with what you type.

A video plays through the Gateway from where you stopped it, in your Atari's own form, whatever its kind
and quality on the server. When you stop it, play another or quit, EVideo tells Jellyfin where you
stopped; one watched to its end is marked watched there. Your phone or television then goes on from the
same place, and so does EVideo from theirs.

The library needs Jellyfin on the Gateway's own Raspberry Pi (the Gateway reaches it there), and your
account in **Options > Settings..., Library**: the platform (Jellyfin), the server's address as your
Atari reaches it (http://192.168.1.x:8096), your user name and password, then **Sign in**. The password
is used for that once and kept nowhere; EVideo keeps the key Jellyfin gives.

## The Performance window

**View > Performance** shows how EVideo keeps up with the video, each second:

- **The processor** (68000, 68030 ...): the share of its time EVideo's work takes: the video's data
  read, kept in memory and drawn. The meter turns yellow, then red, near the top; the mark that stays
  is the most of the last 10 seconds.
- **Frames:** the frames shown a second, against the video's own (green to full: more is better);
  under it the video's frames a second and how many of them came late.
- **Video ready:** how much of the video has come ahead of the place played (the cyan bar). Through
  the Gateway a few seconds are enough; a video all in memory has the rest of it ready.
- **Kept:** how much of the video is kept in memory to jump back in, of its length, and the memory it
  takes.
- **The line at the bottom:** the picture's size and colours, and the rate the video comes at
  ("from a file" for a saved video, "all in memory" once all of it has come).

A click in the window folds it to one line (the processor, the frames and the video ready) and back.
EVideo opens it again at the start where it was if it was open at the end, in the same view.

## Saving a video

EVideo keeps the video in memory as it comes (in TT RAM where the machine has it). A jump back, with
Left or a click on the position bar, plays from memory at once; only a place not kept asks the Gateway
again, and the picture stays on the screen meanwhile.

Once a video has come whole, from its start to its end, **File > Save as...** writes it to a disk as an
`.evd` file, in the screen's own colours and size. **File > Open...** plays such a file without the
Gateway, on a screen with as many colours. A file larger than the memory EVideo keeps a video in can't
be opened on that machine.

On a machine that plays Direct, **File > Open...** also plays an MP4 file from the disk, decoded on
the Atari (see [[Direct]]).

The file dialog is the family's; **Use the system file selector** in Settings, Picture, gives the
system's one instead.

## Direct

On the fast machines (a CT63's 68060, a V4SA's 68080, a 68040 with its FPU, the FireBee) EVideo can
play an MP4 itself, without the Gateway: H.264 pictures and AAC sound, decoded on the Atari by
`vdec.ovl` (FFmpeg's decoders, loaded only while such a video plays). It plays:

- an MP4 file on the disk, with **File > Open...**;
- an MP4 at an `http://` or `https://` address, with **File > Open URL...**, when Settings,
  Gateway, says **Play through: Direct**. The file is read in parts as it plays, so its server must
  give parts (most do). An `https://` address takes `tls.ovl` (on a CT63 `tls060.ovl`) and
  `cacert.pem` beside `evideo.prg`, as the zip has them.

Direct plays in true colour, and in 256 colours (the Falcon's, or a graphics card's) in the
family's 64 picture colours, dithered, held while EVideo's window is on top. The video plays at
its own size; small ones (up to 256 x 144 or so) suit these machines best. Where the machine can't
keep up, EVideo leaves pictures out and keeps to the sound. With **Write a log** on, `evideo.log`
has a line for each second of a Direct video: the time its pictures, their colours and its sound
took, and the pictures shown and left out. YouTube needs the Gateway.

## Keyboard

| Key | What it does |
|---|---|
| Space | Play and pause |
| Left, Right | 10 seconds back and on |
| +, - | Volume up and down, a step at a time |
| Clr Home | Stop |
| Esc, Undo | Stop a video that is still coming |
| ^O | Open a saved video |
| Shift+^O | Open URL |
| Shift+^L | Library |
| Shift+^S | Save as |
| ^, | Settings |
| ^Q, ^U | Quit |
| Help | This guide |

In a dialog, Esc empties the text field the cursor is in, Undo cancels, and Return chooses the
default button.

## Settings

**Options > Settings...** (^,) has four pages, chosen in the list at its left.

**Picture:**

- **Size:** the picture's size on the screen: Auto, 160 x 96, 240 x 144, 320 x 200, or 640 x 400
  where the screen has the room. The picture keeps the video's shape inside it. Auto measures and
  climbs (as above). A larger picture
  needs more of the network and of the processor: if a size you choose can't keep up (the sound
  crackles, or the picture stops and goes), choose a smaller size or fewer frames a second.
- **Colours:** the screen's colours, grey, or black and white. Grey and black and white need less
  of the network on a screen of 16 or 256 colours.
- **Frames a second:** Auto, 6.25, 10, 12.5 or 25. With one of the two on Auto and the other chosen,
  Auto chooses only the one.
- **The video's own colours:** with 16 or 4 colours, the picture takes the screen's colours while
  its window is on top, and the desktop's come back as soon as another window is on top. Untick it
  to keep the desktop's colours: the picture is then dotted in them.
- **Use the system file selector:** File > Open... and Save as... through the system's file selector
  in place of the family's file dialog.

**Sound:**

- **Sound:** the video's sound, on or off. Off, the Gateway sends none, and the network has more
  room for the picture.
- **Quality:** the sound as this Atari plays it, from 8-bit mono at 12.5 kHz (12 KB a second of the
  network) to 16-bit stereo at 49 kHz on a Falcon. What the Atari doesn't play is greyed. More
  quality takes more of the network: on a slow one, the picture keeps fewer frames.

The sound is the video's clock: when the network falls behind, the sound pauses a moment and the
picture waits with it. Another program playing sound keeps it: the video then plays without, and
the info line says so. A plain ST has no sound EVideo plays: the page is greyed there.

**Library:** the platform (None or Jellyfin), the server, your user name and password, and **Sign in**
(see [[The library]]); "Signed in" beside it once Jellyfin has taken them.

**Gateway:**

- **Play through:** the Gateway, or **Direct**: an MP4's address (`http://` or `https://`, `...mp4`) fetched and
  decoded on this Atari, without the Gateway (see [[Direct]]). Direct is offered on a 68040, a
  68060 (a CT63) or a 68080 (a V4SA) with its FPU, and on the FireBee, with `vdec.ovl` beside
  `evideo.prg`. YouTube and the other sites still go through the Gateway.
- **Address and Port:** the Gateway's address on your network, and its video service's port,
  8780.

## The Gateway

EVideo plays through the **AERA Gateway**, a small service on a Raspberry Pi on your network: it
fetches the video, makes each picture ready for your screen, and sends only what changed from one
picture to the next. Your Atari only shows it.

On a Raspberry Pi with Raspberry Pi OS:

    sudo apt install -y git
    git clone https://github.com/whomper/AERA-Gateway
    cd AERA-Gateway
    ./update-pi.sh
    sudo gateway/aera-gateway install video --allow ATARI_IP

To update it: `cd ~/AERA-Gateway && ./update-pi.sh`. To check it: `gateway/aera-gateway status`.

Then in EVideo, **Options > Settings..., Gateway**: its Address (the Pi's address on your network,
such as 192.168.1.20) and Port 8780.

## Troubleshooting

- **"Where is the Gateway?"** No Gateway address is given yet: Options > Settings..., Gateway.
- **"The Gateway doesn't answer"** The Pi is off, its video service isn't installed, or the
  address or port is wrong. On the Pi, `gateway/aera-gateway status` lists what runs.
- **"There is no network"** Start STinG or MiNTnet first.
- **The picture stops and goes on:** the network can't carry the picture as it is. Choose a smaller
  Size or fewer Frames a second in Settings, or Grey.
- **The desktop's colours change while a video plays:** in 16 or 4 colours the picture takes them
  while its window is on top. Untick "The video's own colours" in Settings to keep them.
- **"No video at that address"** The Gateway can't find a video there: check the address.

## About

EVideo is free software, under the GNU General Public License, version 2 or later.

Copyright (C) 2026 AERA | Erez Yaary. github.com/whomper/EVideo
