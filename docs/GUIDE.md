# EVideo - user guide

EVideo plays videos on every Atari with a screen 640 pixels wide: the ST and STE in monochrome or
medium resolution, the TT, the Falcon in 16 or 256 colours or true colour, the FireBee, and a graphics
card in 256 colours or 15, 16, 24 or 32-bit colour. Give it a video's
address, from YouTube or most video sites, and it plays in a window, the picture in the screen's own
colours.

## Getting started

| File | What it is |
|---|---|
| `evideo.prg` | the program, for every ST, STE, TT and Falcon, and a machine with a graphics card |
| `vdec.ovl` | Direct's decoders, loaded only on a machine that plays Direct (see [[Direct]]) |
| `tls.ovl`, `tls060.ovl`, `cacert.pem` | Direct's `https://` addresses (`tls060.ovl` on a CT63) |
| `evideo.hyp`, `evideo.ref` | this guide, for EHypView or ST-Guide |
| `icons/` | the desktop icons: `evideo.rsc` (`evideonv.rsc` under NVDI with its own palette), or `evideo.icn` and `evideomk.icn` |

- **Install:** copy `evideo.prg` into a folder of its own, such as `C:\EVIDEO\`. It keeps its
  settings (`evideo.inf`) beside itself (see [[The settings file]]).
- **The FireBee** has its own package, `evideo-x.y-firebee.zip`, with its own `evideo.prg` (ColdFire code).
  Started on another Atari, that one says "This evideo.prg is for the FireBee. On an ST, STE, TT or
  Falcon, install EVideo's standard package." 
- **This guide:** copy `evideo.hyp` and `evideo.ref` into `C:\GUIDES\`, or beside `evideo.prg`.
  **Help** in EVideo opens it in EHypView or ST-Guide.
- **The Gateway:** EVideo plays through the Gateway's video service. Give its address in
  **Options > Settings..., Gateway** (see [[The Gateway]]).
- **Play something:** choose **File > Open URL...** (Shift+^O), type or paste the video's
  address and press Return. The picture comes after a few seconds: the Gateway fetches the video
  first. An address typed without `http://` is taken as `https://`. Under it, **The last videos:**
  lists the last ten opened, the newest first ("None yet" at first): click one to play it again.
- **Handed a video:** a video dropped on EVideo's icon, or given on its command line (an `.evd` file,
  an MP4 file or a video's address), plays at once; the desktop hands it over while EVideo runs too
  (VA_START). Started by EWeb's Play, EVideo goes back to EWeb when you quit.

**Needs:** TOS 1.04 or newer, MagiC, N.AES or XaAES, or FireTOS; a screen 640 pixels wide (ST high or
medium, TT medium or high, any Falcon mode 640 wide, a graphics card's); 1 MB of memory; a network: STinG or MiNTnet, with a
NetUSBee, an EtherNEC or a serial line.

**With STinG, set the Delay in `STING.CPX` to suit the machine:** 10 on a Falcon or TT, 25 to 50 on
an ST. STinG looks at the network card that often, and a video needs every byte it can bring.

## What EVideo does

- **Plays a video by its address:** YouTube's, and those of the other sites the Gateway knows, or a
  link to an MP4 file.
- **The picture in the screen's own colours:** in monochrome, black and white dots; in 4 and 16
  colours, the video's own colours while its window is on top (or the screen's, as Settings say);
  in 256 colours on a Falcon or TT, the video's own 239 colours, with the desktop's first 16 kept
  (on a graphics card, 64 colours beside the desktop's own); in true colour, true colour. With a
  newer Gateway the colours are chosen afresh for each scene of the film, not once from its first
  picture (a jump back shows a scene in its own colours).
- **With its sound** on an STE, a TT, a Falcon and a FireBee, as the machine plays it (12-bit mono
  at 12.5 kHz where 16-bit sound plays, else 8-bit mono, unless Settings say otherwise). A plain ST
  plays the picture only.
- **Pause, and go back or on:** Space pauses and plays on; the Left and Right keys, and the two
  buttons beside Play, go 10 seconds back and on; a click on the position bar goes there, and the
  bar held follows the pointer, its time with it, until it is let go (as EPlay's). The + and - keys
  set the volume a step at a time.
- **Hebrew:** titles and the library's names in Hebrew read right to left, in the window's title and
  in the library's rows.
- **The picture's size and smoothness:** Settings choose them, or leave them to EVideo ("Auto"). Auto
  measures the video as it plays and climbs a step at a time, a larger picture or more frames a second,
  while the processor has room (it is used to the full), the network brings what the next step needs,
  every frame comes on time and the sound stays whole; it steps back at once when it is too much. Each step joins without a pause: the video plays on
  from what has come while the next comes. The window's info line shows the size and rate playing.
  The first video starts small (160 x 96 in colour, 320 x 200 in monochrome, 12.5 frames a
  second) and Auto measures once the first seconds have come; the next video starts at the step
  Auto reached.
- **Fewer bytes for the same picture:** with the AERA Gateway 1.91 or later, the pictures in 16 and
  256 colours, ST low and true colour come as a codebook: a group of dots seen before is sent as its
  number. **Settings > Picture > Frames: Codebook** asks for it, and an older Gateway sends the pictures as
  before.
- **Tiles, fewer bytes still:** **Frames: Tiles** (with the AERA Gateway 2.10 or later; 16 and 256
  colours) sends the picture as 8 x 8 tiles seen before where the Gateway finds, from the film's first
  seconds and again each half minute, that they serve it better than the codebook; where they don't,
  the codebook's frames. Frames: Original, the default, is the picture as always.

## Windows and menus

EVideo's window holds the picture at the top, and under it a strip of controls. View > Performance
opens a second, small one (see [[The Performance window]]).

- **The info line** under the window's title says what EVideo is doing: "File > Open URL... to
  play a video.", "Connecting to the Gateway...", "The Gateway is fetching the video...", "Opening
  the video...", the size and rate playing ("Auto: 240 x 144, 12.5 frames a second", without
  "Auto: " where Settings chose both; "Playing." for a file), "Paused.", "Stopped.", "The end.",
  "Saved." or "Not saved." Where the video is, its time, is on the strip.
- **The strip:** the same controls as EPlay's: Play/Pause in the middle, the 10 s buttons either side of
  it (10 seconds back and on), Previous and Next further out (dim: they wait for a list of videos); under
  them the time played, the position bar (click on it to go there) and the video's length; the volume on
  the right: press on it, or drag along it, for the sound's volume (from silent to full; EVideo keeps it
  for the next time).
- **File:** Open... (^O) a video saved by EVideo; Open URL... (Shift+^O) a video's address; Library...
  (Shift+^L) your Jellyfin's videos (see [[The library]]); Save as...
  (Shift+^S) the video played, once all of it is in memory (see [[Saving a video]]); Quit (^Q).
- **View:** Performance, the window of how EVideo keeps up.
- **Play:** Play/Pause (Space), Stop (ClrHome), 10 s back (Left), 10 s on (Right).
- **Options:** Settings... (^,); Write a log: `evideo.log` beside the program. Through the Gateway it
  has the request and the Gateway's answer and version, Auto's steps, the library's requests, and a
  line every 10 seconds: "10 s: 58 KB/s, reads 160 ms apart at most; 12.0 frames a second, 4 late;
  1440 ms ready" (the rate the video came at, the longest wait between two reads of the network, the
  frames shown and how many came late, and how much of the video was ready ahead), and after it where
  those 10 seconds went: "10 s time: GEM's event call 2830 ms, reads 1710, frames 1020, sound 1390,
  windows 120, packets taken into memory 640, the rest 2305; the longest turn 45 ms", and the longest
  single time of each. The next lines split the rest and the sound: "10 s rest: the player's step 6100 ms
  whole, its own other work 900; outside the event call, the windows and the step 120" (the player's own
  work apart from what is counted above, and what lies outside it), "sound work in 10 s: the feed 1390 ms
  in 310 writes of 190 KB: unpacking 800, up-sampling 0, volume 0, the ring's own 190; the packets looked
  at 400" (the sound's time by part) and "sound tick in 10 s: 2400 ticks, 260 ms in them (108 us each, the
  longest 16000 us; other interrupts that came meanwhile count too)" (the sound's own interrupt). Send them
  with a report of a fault.
- **Help:** EVideo help (Help), this guide; Keys...

## The library

**File > Library...** (Shift+^L) shows the videos of your **Jellyfin** server: **Continue watching**
(what you stopped part way, the latest first), **Movies** and **Shows** (a series, its seasons, their
episodes). Down and Up pick a row, Return or a double click opens a series or a season and plays a film
or an episode; Find narrows the rows to the names with what you type.

A video plays through the Gateway from where you stopped it, in your Atari's own form, whatever its kind
and quality on the server. When you stop it, play another or quit, EVideo tells Jellyfin where you
stopped; one watched to its end is marked watched there. Your phone or television then goes on from the
same place, and so does EVideo from theirs. While a video plays or is paused, the library's window stays as
it is, open or not: its rows and pictures are fetched again once the video is stopped or ended, so
that the network and the processor are the video's, and playing on after a pause starts at once.

The library needs Jellyfin on the same machine as the AERA Gateway (the Gateway reaches it there), and your
account in **Options > Settings..., Library**: the platform (Jellyfin), the server's address as your
Atari reaches it (http://192.168.1.x:8096), your user name and password, then **Sign in**. The password
is used for that once and kept nowhere; EVideo keeps the key Jellyfin gives.

## The Performance window

**View > Performance** shows how EVideo keeps up with the video, each second while it is the window on
top, and each 5 seconds while another window is (the window's drawing then takes none of the video's time):

- **The processor** (68000, 68030 ...): the share of its time EVideo's work takes: the video's data
  read, kept in memory and drawn. The meter turns yellow, then red, near the top; the mark that stays
  is the most of the last 10 seconds.
- **Frames:** the frames shown a second, against the video's own (green to full: more is better);
  under it the video's frames a second and how many of them came late.
- **Video ready:** how much of the video has come ahead of the place played (the cyan bar). Through
  the Gateway a few seconds are enough; a video all in memory has the rest of it ready.
- **Kept:** how much of the video is kept in memory to jump back in, of its length, and the memory it
  takes.
- **The line at the bottom:** the picture's size and colours, then the network: for example
  "240x144, 239 Col; UDP 46 KB/s, top 97; reads 17 ms": the way the video comes (UDP or TCP, see
  [[The Gateway]]), the rate it comes at now, the most it came at ("top"), and the longest wait
  between two reads of the network ("reads"). "from a file"
  for a saved video, "all in memory" once all of it has come, "Connecting..." before the picture,
  "Nothing plays." with no video.

A click in the window folds it to one line (the processor, the frames and the video ready) and back.
EVideo opens it again at the start where it was if it was open at the end, in the same view.

## Saving a video

EVideo keeps the video in memory as it comes (in TT RAM where the machine has it). A jump back, with
Left or a click on the position bar, plays from memory at once; only a place not kept asks the Gateway
again, and the picture stays on the screen meanwhile. The log says which it was, and for a place not
kept, the part of the video memory held.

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

Direct plays in true colour, and in 256 colours (the Falcon's, or a graphics card's) in 216
colours (registers 16 to 231), dithered, held while EVideo's window is on top. The video plays at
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
| ClrHome | Stop |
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

- **Size:** the picture's size on the screen: Auto, 160 x 96, 240 x 144, 320 x 200, 480 x 300, or 640 x 400
  where the screen has the room (480 x 300 and 640 x 400 are greyed on a screen under 400 lines). The picture keeps the video's shape inside it. Auto measures and
  climbs (as above). A larger picture
  needs more of the network and of the processor: if a size you choose can't keep up (the sound
  crackles, or the picture stops and goes), choose a smaller size or fewer frames a second.
- **Colours:** the screen's colours, grey, or black and white. Grey and black and white need less
  of the network on a screen of 16 or 256 colours.
- **Frames a second:** Auto, 6.25, 10, 12.5 or 25. With one of the two on Auto and the other chosen,
  Auto chooses only the one.
- **Frames:** **Original** (the default), **Codebook** or **Tiles**. Codebook sends a picture's repeated
  parts once and needs fewer bytes of the network, but its picture is coarser; Original's looks more
  natural. Tiles sends 8 x 8 tiles seen before where the Gateway finds they serve the film better,
  the codebook's frames elsewhere (16 and 256 colours; with the AERA Gateway 2.10 or later).
- **The video's own colours:** with 16 or 4 colours, the picture takes the screen's colours while
  its window is on top, and the desktop's come back as soon as another window is on top. Untick it
  to keep the desktop's colours: the picture is then dotted in them.
- **Use the system file selector:** File > Open... and Save as... through the system's file selector
  in place of the family's file dialog.

**Sound:**

- **Sound:** the video's sound, on or off. Off, the Gateway sends none, and the network has more
  room for the picture.
- **Quality:** the sound as this Atari plays it: "12-bit mono, 12.5 kHz" (the first where 16-bit
  sound plays, 18 KB a second of the network), "12-bit mono, 25 kHz", "12-bit stereo, 25 kHz",
  "Compact mono, 12.5 kHz" (the least: 12 KB a second, a little rougher), the 8-bit ones (the first
  on an STE or TT, 12 KB a second at 12.5 kHz), and 16-bit stereo up to 49 kHz on a Falcon. 12-bit
  and Compact are made into 16-bit on the Atari. What the Atari doesn't play is greyed. More quality
  takes more of the network: on a slow one, the picture keeps fewer frames.
- **Lower it when the network is short** (on): when the network can't bring the video and the sound
  together (the video stops for the network, or the Gateway leaves out a fifth of the frames), the
  sound goes one quality lower and the video goes on from where it was, as when a setting is changed:
  the picture comes before the sound. It goes no lower than the least this Atari plays, at most once
  a half minute, and back to the Quality chosen when you choose another.

The sound is the video's clock: when the network falls behind, the sound pauses a moment and the
picture waits with it. Another program playing sound keeps it: the video then plays without, and
the info line says so. A plain ST has no sound EVideo plays: the page is greyed there.

**Library:** the platform (None or Jellyfin; "Jellyfin beside the AERA Gateway."), the server, your
user name and password, and **Sign in** (see [[The library]]); "Signed in" beside it once Jellyfin
has taken them, else "Not signed in". Sign in with no platform chosen says "Choose the library's
platform first."; a refusal says "Not signed in:" and Jellyfin's reason.

**Gateway:**

- **Play through:** the Gateway, or **Direct**: an MP4's address (`http://` or `https://`, `...mp4`) fetched and
  decoded on this Atari, without the Gateway (see [[Direct]]). Direct is offered on a 68040, a
  68060 (a CT63) or a 68080 (a V4SA) with its FPU, and on the FireBee, with `vdec.ovl` beside
  `evideo.prg`. YouTube and the other sites still go through the Gateway.
- **Through the Gateway: Address and Port:** the Gateway's address on your network, and its video
  service's port, 8780.
- **Network:** **UDP** (the default) or **TCP**: the way the video comes from the Gateway (see
  [[The Gateway]]).

## The Gateway

EVideo plays through the **AERA Gateway**, a small service on your network: it fetches the video,
makes each picture ready for your screen, and sends only what changed from one picture to the next.
Your Atari only shows it.

Set up the AERA Gateway as its own page says (github.com/whomper/AERA-Gateway), with its video
service: `aera-gateway install video --allow ATARI_IP`. To check it: `aera-gateway status`.

Then in EVideo, **Options > Settings..., Gateway**: its Address (the Gateway's address on your
network, such as 192.168.1.20) and Port 8780.

**UDP:** with AERA Gateway 1.93 or later, the video comes as UDP datagrams, and the TCP connection only
carries EVideo's short reports. On a network that loses a frame now and then, a lost datagram is asked for
again while the video plays on from what is ready, where TCP stops for a quarter of a second each time,
and it takes about half the processor TCP does. Where no datagram comes (a firewall, an older stack) or the
network loses too much, EVideo goes on over TCP by itself, from the same place; the Performance window's
line says which way, and the log why. **Network: TCP** in Settings, Gateway, keeps to TCP. With a Gateway
newer than 2.1 (video service 1.9) the datagrams go in pairs, which a network card that holds four frames
takes better, and the rate rises while at most one datagram in forty is lost.

With that Gateway each frame also carries a sixteenth of the picture exactly, a different sixteenth each
time round, so that a change too small to send at the picture's threshold (when the network is short, the
Gateway keeps more frames and sends only the larger changes) doesn't stay unsent for long.

With AERA Gateway 1.94 or later, the Gateway reads a video site ahead of the video (a pause of the site
of a minute or so goes unseen), looks a video up again by itself when the site refuses its address
part way, and remembers a video's lookup for 20 minutes, so that a jump or a change of size starts at
once. Where a video has more than one sound track, it sends the video's own (the original language,
or Jellyfin's default), and the log names the others. When the site stops a video for good, EVideo
says "The video stopped at the site:" and why.

## Troubleshooting

- **"Where is the Gateway?"** No Gateway address is given yet: Options > Settings..., Gateway.
- **"The Gateway doesn't answer"** The AERA Gateway is off, its video service isn't installed, or
  the address or port is wrong. On the Gateway, `aera-gateway status` lists what runs.
- **"There is no network"** Start STinG or MiNTnet first.
- **The picture stops and goes on:** the network can't carry the picture as it is. Choose a smaller
  Size or fewer Frames a second in Settings, or Grey.
- **The desktop's colours change while a video plays:** in 16 or 4 colours the picture takes them
  while its window is on top. Untick "The video's own colours" in Settings to keep them.
- **"No video at that address"** The Gateway can't find a video there: check the address.
- **The Gateway's other reasons**, shown as it gives them: "Not a video's address" (not a video
  site's page or a video file), "The address is on the home network" (the Gateway fetches only from
  the internet), "No such host", "The site took too long", "Too many videos at once" (another is still
  playing from the Gateway: wait a moment), "No such video in Jellyfin", "Jellyfin isn't answering on
  the Gateway.".
- **"EVideo plays on screens of 2, 4, 16 or 256 colours, true colour and monochrome."** The screen's
  mode isn't one EVideo draws in: choose another in the desktop.
- **"EVideo: not enough memory for the video."**, **"There isn't enough memory to play the video."**,
  **"Not enough memory to save the video."** Close another program, or choose a smaller Size.
- **"This video is larger than the memory EVideo can keep it in (N KB of N KB)."** A saved video too
  large for this machine.
- **"EVideo can't open that file."**, **"EVideo can't write that file."**, **"The video couldn't be
  written: is the disk full?"** The disk or the folder.
- **"This video was saved on a screen of another kind: it plays only on one with as many colours."**
- **"EVideo can't play this MP4 here: ..."**, **"EVideo can't play this video: ..."** Direct: the file
  isn't H.264 and AAC, or the machine can't play it (see [[Direct]]).
- **"The video's stream is damaged."**, **"The Gateway sent another picture format than asked
  for."** Update the AERA Gateway; play the video again.
- **"The Gateway closed the connection."**, **"The file ends before the video does."** The video
  stopped coming: play it again.
- **"No sound: not enough ST RAM for it, or a rate this Atari doesn't play."**, **"This Atari doesn't
  play this sound: the video plays without it."**, **"Another program has the sound: the video plays
  on without it."** Choose another Quality, or close the other program.
- **"The port is a number from 1 to 65535. The Gateway's video service listens on 8780."**
- **A long pause:** after about nine and a half minutes paused, the Gateway lets the video go; Play
  then asks it again from the same place.

## The settings file

EVideo keeps its settings in `evideo.inf` beside `evideo.prg`, a line each, `KEY=value`, with a
note above each. Settings writes it; it can also be edited by hand while EVideo isn't running.

| Key | What it holds |
|---|---|
| GATE, GATEPORT | the Gateway's address and its video service's port (8780) |
| SIZE | 0 Auto, 1 160x96, 2 240x144, 3 320x200, 5 480x300, 4 640x400 |
| COLOURS | 0 the screen's, 1 grey, 2 black and white |
| FPS | 0 Auto, 1 6.25, 2 10, 3 12.5, 4 25 |
| OWNCOLOURS | 1: with 16 or 4 colours, the video's own while its window is on top |
| SOUND, SOUNDQUALITY, VOLUME | sound on (1) or off (0); its quality, 0 to 10 as the Quality list; the volume, 0 silent to 24 full |
| ROUTE | play through: 0 the Gateway, 1 Direct |
| UDP | Network: 1 (the default) the video by UDP where it works, else TCP; 0 TCP always |
| CODEBOOK | Frames: 0 Original (the default), 1 Codebook, 2 Tiles (EVideo 1.3's own key TILES=1 is read as 2) |
| SOUNDAUTO | 1 (the default): Lower it when the network is short |
| LOG | 1: Write a log |
| SYSFSEL | 1: Use the system file selector |
| AUTO | what Auto measured fits, as size,fps (EVideo writes it) |
| LIBRARY, LIBSERVER, LIBUSER, LIBUID, LIBKEY, LIBDEVICE, LIBVIEW | the library: 0 none or 1 Jellyfin, and your account (the key Jellyfin gave; never the password) |
| ADDRESS, URL1 to URL10 | the last video's address; Open URL's last videos |
| FOLDER | the folder a video was last opened from or saved to |
| WINDOW, LIBWINDOW, LOADWINDOW | the windows' places, and whether the library and Performance windows were open |

## About

EVideo is free software, under the GNU General Public License, version 2 or later.

Copyright (C) 2026 AERA | Erez Yaary. github.com/whomper/EVideo
