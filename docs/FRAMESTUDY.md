# The frame-coding study

The study was decided on 10 Dec 2026: measurements first, then a proposal with figures, nothing built before the
owner's go. It asks one question: how the Gateway's frames could travel in fewer bytes, so that a stock Falcon
on a 50-100 KB/s network plays the whole 12.5 frames a second instead of about 6.

For each idea and each case of the corpus, it gives:
- the bytes a second at 12.5 frames a second;
- what unpacking a frame costs on a stock Falcon and an 8 MHz ST;
- what an older EVideo and an older Gateway would see.

The tools are in `tools/framestudy/`; each says in its header how to run it. Their output is in
`tools/framestudy/results/` (FSBENCH's rows in `results/fsbench/`).

## The corpus and the measure

Three cases from [CORPUS.md](CORPUS.md), 20 s of each at 12.5 frames a second, at the Gateway's sizes:
- **typical:** Big Buck Bunny from 2:00;
- **heavy:** Big Buck Bunny from 6:00, the camera moving;
- **zoom:** every pixel changing.

**Today** means aeravid's frames: the 16-pixel groups that changed by more than its threshold (8), sent in runs.
`study.py`'s "today" matches aeravid's own output to within 0.2 KB/s.

**The error** is how far the screen is from the film itself, not from today's screen:
- it is the mean difference of the average colour of each 4×4 cell (the dither's own cell), 0-255 a gun, over
  every frame;
- the dither alone, with every group sent, leaves about 2.7 in 256 colours.

## 1. The same screen in fewer bytes

These ideas change only how the bytes are packed; the screen is the same as today's.

| Case | Today | Plane mask | Fill, rows above, moves | Change bitmap | LZ4 | Deflate |
|---|---|---|---|---|---|---|
| f8 240×135 typical | 75.3 | 75.8 | 75.3 | 71.5 | 73.2 | 65.3 |
| f8 240×135 heavy | 143.7 | 146.3 | 143.4 | 137.2 | 141.3 | 129.4 |
| f8 240×135 zoom | 122.4 | 119.4 | 122.2 | 112.8 | 117.1 | 100.8 |
| f8 320×180 typical | 132.0 | 131.7 | 131.9 | 126.3 | 127.0 | 111.3 |
| tc16 320×180 typical | 250.3 | (none) | 250.2 | 244.9 | 230.5 | 182.7 |
| st4 240×135 typical | 40.2 | 41.4 | 40.1 | 36.1 | 38.2 | 31.0 |
| mono 320×180 typical | 23.0 | 30.1 | 24.0 | 17.6 | 20.5 | 12.9 |

All figures are KB/s. What the ideas are:
- **Plane mask:** each sent group's changed planes only.
- **Fill, rows above, moves:** a run of one group repeated; the groups 4 rows above; the old screen at the frame's
  motion. Exact matches only.
- **Change bitmap:** a bit for each group instead of the runs' 4-byte heads.

What the table shows:
- **The dither stops the picture repeating exactly,** so the plane mask, the fills and the moves save 0-4%, and
  sometimes cost bytes.
- **The change bitmap saves 4-8%,** and 24-34% in mono, where a group is only 2 bytes.
- **Packing the whole frame:** deflate saves 10-27% (mono about 45%); LZ4 saves 2-9%.

## 2. A screen near today's, judged against the film

> **Corrected after 0.12 (12 Dec 2026).** The error below, the 4×4 cells' average colour, misses one thing the eye
> sees at once: a book's group put on a row of another dither phase (the row & 3). Its dither then lines up with
> the rows round it as vertical lines, and the cells' averages hardly move. aeravid now finds a group only among
> those put on rows of its own phase, and within 0.7 of the threshold (videogate 1.4). At threshold 8,
> f8 240×135, 20 s each (`video/test_aeravid.py` checks the phase):
>
> | Case | Today | 0.12's codebook (lines) | The codebook now |
> |---|---|---|---|
> | typical | 75.4 KB/s, err 3.4 | 37.4 KB/s | 58.9 KB/s, err 3.7 (78%) |
> | heavy | 143.9, err 3.3 | 57.9 | 108.6, err 3.6 (75%) |
> | zoom | 135.5, err 3.8 | 76.8 | 104.8, err 3.8 (77%) |
>
> So the codebook saves about a quarter at the same picture, not a half: a quarter more frames on a link that
> limits them. The figures below are the study as it was.

These ideas change the screen itself, so each is judged by its error against the film. The saving is against today
at the same error, read off today's curve over thresholds 8-32.

| Idea | Saving at the same error |
|---|---|
| Keep a pixel's old pen while it is as near the source | 3-28% **worse** than raising the threshold |
| The change test on the cells' average colour (no other change) | 4-12% |
| **A codebook of groups, at its threshold 8** | **23-56%** |
| **A codebook of groups, at its threshold 12** | **34-78%** |

**How the codebook works.** Both ends keep a book of the last 4096 groups sent; the oldest is replaced first.
- A changed group near one in the book goes as that group's u16 number, and the Atari copies the group from its
  book.
- A group near none goes whole, and joins the book.
- "Near" is the cells' average colour within the threshold.

The codebook at its threshold 8, by case:

| Case | Today, threshold 8 | Codebook, threshold 8 | Saving at the same error |
|---|---|---|---|
| f8 240×135 typical | 75.3 KB/s, err 3.3 | 36.0 KB/s, err 4.4 | 27% |
| f8 240×135 heavy | 143.7, err 3.3 | 55.2, err 4.6 | 46% |
| f8 240×135 zoom | 122.4, err 3.6 | 70.5, err 4.2 | 37% |
| f6 240×135 typical | 56.9, err 5.8 | 29.4, err 6.6 | 23% |
| f8 320×180 typical | 132.0, err 3.3 | 57.9, err 4.6 | 31% |
| f8 320×180 heavy | 258.7, err 3.3 | 92.6, err 4.8 | 48% |
| tc16 320×180 typical | 250.3, err 2.3 | 91.0, err 3.8 | 42% |
| tc16 320×180 heavy | 502.3, err 2.7 | 150.4, err 4.4 | 56% |
| f8 480×270 heavy | 588.4, err 3.5 | 192.8, err 5.4 | 50% |
| st4 240×135 heavy | 72.3, err 11.6 | 33.8, err 12.5 | 33% |

All 21 rows are in `results/studyq-*.txt`.

**The trails on fast motion** come from today's threshold. When the link can't carry the frames, videogate raises the
threshold up to 32, and moving parts then stay behind. On the heavy case at f8 240×135:
- today at threshold 32 is 41 KB/s with an error of 10.5;
- the codebook at 12 is 27.5 KB/s with an error of 6.1.

That is a visibly better picture in fewer bytes.

**Mono gains nothing** from the codebook: a group's number is as big as the group.

## 3. Unpacking on the Atari

FSBENCH unpacks each way's frames, held in memory, on the machine itself, timed on its 200 Hz clock. The table
gives ms a frame, the average of 5 s of frames.

| Machine, case | Today (vid_frame, EVideo's assembly) | Today (fast C) | Codebook (fast C) | LZ4 (C) | Deflate (C) |
|---|---|---|---|---|---|
| Falcon-4, f8 240×135 typical | 3 | 4 | 5 | 18 | 123 |
| Falcon-4, f8 240×135 heavy | 6 | 6 | 8 | 25 | 193 |
| Falcon-4, f8 240×135 zoom | 4 | 5 | 6 | 23 | 152 |
| Falcon-4, f6 240×135 typical | (vid_frame6) | 3 | 7 | 16 | 107 |
| Falcon-4, f8 320×180 typical | 6 | 7 | 9 | 31 | 216 |
| Falcon-4, tc16 320×180 typical | 11 | 12 | 16 | (memory) | 489 |
| Falcon-4, f8 480×270 typical | 14 | 15 | 20 | (memory) | 486 |
| ST, st4 240×135 typical | 10 | 12 | 19 | 65 | 343 |
| ST, st4 240×135 heavy | 14 | 21 | 30 | 92 | 591 |
| ST mono, mono 320×180 typical | 8 | 13 | 21 | 54 | 217 |
| ST mono, mono 320×180 heavy | 10 | 19 | 34 | 73 | 299 |

"(memory)": LZ4's file of 5 s didn't fit in Falcon-4's 4 MB with the rest.

"Fast C" means one function a format, the group's size a constant and its copy unrolled. On the Falcon it comes
within a ms of EVideo's assembly. On the 68000 it is about 1.5× it, so in assembly the codebook should be about
13-20 ms a frame on the ST.

A frame has 80 ms at 12.5 frames a second.

The codebook rows unpack fewer bytes than today's, but at the codebook's own threshold-8 screen (section 2), so
their screens differ from today's by design.

What this shows:
- **The codebook adds 1-6 ms a frame on the Falcon** and about 5-10 ms on the ST, while sending half the bytes or
  less.
- **Deflate is too slow everywhere:** 107-489 ms a frame on the Falcon and 217-591 ms on the ST.
- **LZ4 triples the unpacking** for a 2-9% saving.

## 4. The Gateway's part

**The search.** For each changed group, the Gateway finds the nearest group in the book (`vqsearch.c`, on the
heavy f8 320×180 case, 1,400 changed groups a frame):

| Search | Time a frame (2.1 GHz Xeon) | Groups found in the book |
|---|---|---|
| Every entry | 75 ms | 80.6% |
| By bucket of average colour, ±1 | 3.4 ms | 79.7% |

The bucketed search loses almost nothing. At 12.5 frames a second it is about 4% of this core. My estimate is
13-21% of one Pi 4 core, to be measured on the Pi in the build phase.

**The book on the Atari:** 4096 groups, which is 32 KB for st4, 48 KB for f6, 64 KB for f8 and 128 KB for tc16.

## 5. What an older EVideo and an older Gateway see

The codebook would come as a new packet kind, sent only to an EVideo that asks for it.
- **An older EVideo never asks,** so it gets today's V packets from any Gateway.
- **An older Gateway ignores the ask** and sends V packets; a newer EVideo plays them as today.

The change test on the cells' average colour lives only in the Gateway, so any EVideo sees the same packets, in
fewer bytes.

**Jumps in memory replay from a kept picture.** With the codebook, the replay also needs the book as it was at that
picture, either:
- kept beside the picture: 64 KB for f8, more memory a picture; or
- cleared by the Gateway at points the Atari keeps pictures, which costs some of the saving each time.

This is to be chosen and measured in the build phase.

## 6. The proposal

1. **The codebook, for st4, f6, f8 and tc16** (not mono).
   - It is asked for by EVideo and is a new packet kind, so older programs see no change.
   - Its decoder goes in assembly beside vid_frame (common's vidcopy.S, through the hub).
   - The bucketed search goes in aeravid.
2. **The change test on the cells' average colour,** in aeravid, with or without the codebook: 4-12% at no cost to
   the Atari.
3. **The change bitmap,** for mono at least (24-34%): it is how the codebook's changed groups would be listed too.
4. **Dropped:**
   - the plane mask, fills, rows above and moves: the dither stops exact repeats;
   - keeping old pens: worse than raising the threshold;
   - LZ4 and deflate: too slow to unpack for what they save.

**What it would mean for a stock Falcon on a 50-100 KB/s link, f8 240×144:**
- **typical film:** today needs 75 KB/s at threshold 8, and so plays in bursts; the codebook needs 36 KB/s at
  about today's threshold-16 picture.
- **heavy film:** today needs 144 KB/s; the codebook needs 55 KB/s.

Both fit the link at the full 12.5 frames a second.

**The owner's decisions:**
- whether to build it;
- which threshold Auto starts the codebook at: 8 for the picture, or 12 for the bytes.

**Its size:**
- the encoder in aeravid and the ask in videogate;
- a Gateway release through its session;
- the decoder and the book's memory in EVideo;
- rigs for the replay and for an older Gateway and EVideo;
- the Pi's search time measured on the Pi.

It would come as one release of EVideo with its Gateway.

## 7. Later findings (23 Dec 2026): 8×8 tiles, and the sound's DMA

### 7.1 Tiles in a book, from the STV format

The STV format (the STVQVIEW player's, studied 23 Dec 2026) codes the picture as 8×8 tiles in a book of 2048 that
both ends keep, new tiles coming in the stream (a u32 mask a column of tiles: a set bit, unchanged; then a u16 a
changed tile). A tile is the dither's period (4) twice over, so a book tile put anywhere keeps its dither's phase:
no row-phase rule (section 2's correction) and one number for 64 pixels, not 16.

`tools/framestudy/studytile.py` codes the corpus that way (`tile@T`: the same change test as the groups' book, the
cells' average colour within T) beside section 2's groups (`vq@T`), 20 s each at 12.5 frames a second, heights of a
multiple of 8 (240×136, 320×184). Results: `results/studytile-*.txt`. KB/s at the same error (the error read off
each curve), tiles against groups:

| Case | Format | Highest quality (error ≈ 4-5; st4 ≈ 12-13) | Middle | Lowest rates |
|---|---|---|---|---|
| typical | st4 240×136 | -18% | -33% | -54 to -56% |
| typical | f8 240×136 | +18% | -17% (error 9) | -36% (error 12) |
| typical | f8 320×184 | +12% | -26% (error 9) | -46% (error 12) |
| heavy | st4 240×136 | -38% | -57% | -67% |
| heavy | f8 240×136 | -9% | -18% to -52% | -58% |
| heavy | f8 320×184 | -10% | -22% to -58% | -65% |
| zoom | st4 240×136 | -34% | -60% | -69 to -74% |
| zoom | f8 240×136 | -16% | -49% | -64 to -69% |
| zoom | f8 320×184 | -22% | -53% | -66 to -71% |

So in 16 colours tiles are smaller at every error measured; in 256 colours they cost 12-18% more only at the very
highest quality of an ordinary film (a tile is 64 bytes whole there) and save a third to two thirds elsewhere,
most where the link is short and the picture busy.

Measured afterwards (23 Dec 2026), in Hatari and on the host, nothing on a real machine:

**Unpacking on the Atari** (FSBENCH's new way TL, `results/fsbench/*240x136.txt`; 5 s of each case, tile
threshold 12; the screen after is the coder's own, checked by a sum). Milliseconds a frame, with a frame's 80 ms
at 12.5 a second:

| Machine, case | Groups' book (fast C) | Tiles, MOVEP | Tiles, byte writes |
|---|---|---|---|
| Falcon-4, f8 typical | 5 (71 KB/s) | 8 (29 KB/s) | 11 |
| Falcon-4, f8 heavy | 8 (84 KB/s) | 13 (18 KB/s) | 19 |
| ST, st4 typical | 19 (41 KB/s) | 22 (9.7 KB/s) | 31 |
| ST, st4 heavy | 30 (48 KB/s) | 35 (8.1 KB/s) | 52 |

(The KB/s are the files', the first frame whole in 5 s; the tile threshold 12 is not the groups' 8, so the screens
differ: the equal-error comparison is the table above.) A tile costs 1.1-1.6 times the groups' book to unpack, in
a quarter to a half of the bytes. MOVEP (68000 to 68030) is 30-40% quicker than four byte writes; a 68060
traps MOVEP and a ColdFire has none, so those take the byte writes (the 060's and ColdFire's cost not measured).

**The Gateway's search** (`tilefeat.py`, `vqsearch.c` with K = 2048, `results/tilesearch.txt`; f8 320×184, 20 s,
this machine, a 2.1 GHz Xeon; a Pi 4 core is perhaps four times slower): the changed tiles a frame are 110-270 at
threshold 12 and 6; the search of every entry costs 3.2-6.5 ms a frame, the bucketed one (±2 buckets of the
average colour) 0.4-1.1 ms and finds as many tiles in the book. At 12.5 frames a second that is 0.5-1.4% of a
core here for the bucketed search, so perhaps 2-6% of a Pi core; even the plain search is under a third of one.

What this still does not show: jumps (the book as it was, as section 5 says of the groups' book); the eye (the
error is the study's measure); the Atari's cost on the 060 and ColdFire.

### 7.2 The sound's DMA

STV's player copies each frame's 8-bit sound into the STE's DMA ring and does nothing else to it. EVideo's default
(12-bit mono, 12.3 kHz) is unpacked into a 16-bit stereo ring: four bytes written to ST RAM for each sample, 49
KB/s, against 12.3 KB/s for 8-bit mono.
- **In Hatari** (Falcon:256, 30 s, per 10 s; the 250 Hz tick is under 1% of the time): 12-bit mono, unpacking 293-348 ms; 8-bit mono (SOUNDQUALITY=4), 0-73 ms
  with the volume 19-20 ms: the feed about half.
- So the 8-bit mono step already in the quality list takes about half the sound's cost away (in Hatari); its price
  is noise. Measured on the host (20 s of the typical film's sound, 12,292 Hz mono, A-weighted noise against
  12-bit linear, `tools/framestudy` has no script for it: a numpy sketch of 40 lines):

  | Sound | Normal level | A quiet passage (24 dB down) |
  |---|---|---|
  | 12-bit linear | 0 dB | 0 dB |
  | 8-bit linear | +23.9 dB | +21.0 dB |
  | Compact (G.711 u-law, 8-bit) | +13.8 dB | -4.5 dB |

  The noise of 8-bit linear is 4 bits' worth, 24 dB, not the 16 dB the 9 Dec 2026 decision gave (that was against
  Compact, I think; not rechecked). Compact is better than 12-bit on quiet passages and 14 dB worse on loud ones.
- **Noise shaping the 8-bit stream does not help at this rate:** error feedback with a first or second order
  high-pass shape (and TPDF dither) measured +26 to +34 dB, worse than plain 8-bit's +24, because a 12.3 kHz
  stream has only 3 kHz between the speech band and its Nyquist for the noise to go to, and the ear's weighting is at
  its highest there. Dropped.
- **Compact costs as much processor as 12-bit** in Hatari (unpacking 221-435 ms in 10 s against 293-348): both
  write four bytes a sample into the ring; Compact saves network bytes, not time.
- What is left: 8-bit linear straight to the DMA (no unpacking; the volume by the codec's attenuation, 1.5 dB steps,
  or on the bytes at about 20 ms), at +24 dB of noise, which is the owner's ear to judge; or an assembly unpack
  (about a fifth off the 12-bit's, my estimate from the 1.1 change's instruction count, not measured).

### 7.3 The palette (23 Dec 2026)

aeravid chooses a stream's palette once, by a median cut of the first frame it is given, and videogate gives it
none (but for black and white, or a `pal=` the Atari asks with, which 1.0's requests do not); STV sends a new palette at each scene (6-51 in the three files studied).
`tools/framestudy/studypal.py` measures what that costs: 60 s of the film at 12.5 frames a second, 240×136, every
frame drawn whole with a palette (the palette alone: no threshold), the study's error (4×4 cells' average colour
against the film), the mean over the frames. Pillow's median cut stands in for aeravid's own. The three stretches
are the film's start (a dark first frame), 2:00 (typical) and 6:00 (heavy), with 6-15 scenes each (a cut: the mean
difference of 32×18 greys over 22).

| Case | `first` (today's) | `global` (one palette, the whole stretch: a file's two passes) | `scene6` (from a scene's first 6 frames) | `lead` (a window of 2 s each 2 s, put in where 25% nearer) | `scene` (the whole scene: the best) |
|---|---|---|---|---|---|
| opening f8 | 61.6 | 3.4 | 5.3 | 2.6 | 2.6 |
| opening st4 | 64.6 | 14.6 | 10.3 | 8.4 | 8.7 |
| typical f8 | 5.4 | 2.8 | 2.3 | 2.4 | 2.1 |
| typical st4 | 13.1 | 11.7 | 8.4 | 9.9 | 8.1 |
| heavy f8 | 23.6 | 3.2 | 4.3 | 2.8 | 2.5 |
| heavy st4 | 32.9 | 9.9 | 11.4 | 7.7 | 7.3 |

What it shows:
- **Today's palette is the largest error in this study.** On an ordinary stretch it is 5.4 (f8) and 13.1 (st4)
  against 2.1 and 8.1 with a palette for each scene; where the first frame is not like the rest (a dark title, a
  fade, a stream started at a scene's start) it is 24-65, a picture in the wrong colours: the 95th percentile
  frame is at 62-155. The threshold and tile ideas of sections 2 and 7.1 move the error by 1-3.
- **A palette for each scene, found from the lead** (`lead`: the Gateway looks 2 s ahead, as it does for the
  preroll) reaches within 0.3-0.5 of the best (`scene`) in f8 and 0.4-1.8 in st4, with 7-12 palette changes
  in 60 s. `scene6` (a scene's first 6 frames) is not enough: a fade or a pan changes the colours after them.
- **A change costs little:** the registers (st4 32 bytes, f8 717) and the picture sent whole at a cut, which a cut
  mostly is: 0.2-2.3 KB over what the cut sends anyway, of a whole picture's 16 or 32 KB.

What it needs, and does not show:
- **EVideo already takes a `P` packet at any place** (`got_palette`), but the pens a codebook holds, and the
  pictures a jump replays from, are in the old palette: the book is cleared at a palette change (as the Gateway
  clears it each 5 s now), and a kept picture keeps its palette. To build and test.
- **f6's** 64 pens and **tc16** (no palette) are not measured; **f8's** 239 colours are shared with the desktop's
  16 as `RES_FIRST` says.
- **The eye** is not measured: a change of palette at a cut cannot be seen as a flash if the whole picture is sent
  with it in the same frame (the registers set between two frames' picture), which it can be at the Atari's
  vertical blank only; where it is drawn by the CPU as the player does, a frame may show the new palette over
  the old picture for a part of its drawing. To be seen in Hatari before it is proposed.
