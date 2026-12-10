# The frame-coding study: where it stands (10 Dec 2026)

The study (decided 10 Dec 2026): measurements first, then a proposal with figures. Nothing is built before the owner's go.
For each idea and each corpus case, the report gives:
- KB/s at 12.5 fps;
- the unpacking cost on Falcon-4 and the 8 MHz ST;
- what an older EVideo and Gateway would see.

The tools are in this folder; their headers say how to run them. Raw figures are in `results/`.

## What the figures say so far

Corpus: `bbb480.webm` typical (2:00) and heavy (6:00), and `zoom.mp4`, 20 s each at 12.5 fps (docs/CORPUS.md).
`study.py`'s "today" matches aeravid's bytes to within 0.2 KB/s.

**The same screen in fewer bytes** (`study.py`, `studyh.py`), saving against today:

| Idea | Saving | Note |
|---|---|---|
| plane mask, fill runs, rows 4 above, exact moves | 0-4%, sometimes worse | The dither stops pictures from repeating exactly. **Dropped.** |
| a bitmap of the changed groups instead of run heads | 4-8%; mono 24-34% | Cheap to unpack. |
| deflate a frame | 10-27%; mono about 45% | **Too slow:** 106-214 ms a frame to unpack on Falcon-4 in C, over the 80 ms a 12.5 fps frame has. |
| LZ4 a frame | 2-9% | +50-60% on the unpack time. Marginal. |

**A screen near it, judged against the film** (`studyq.py`). The error is the mean difference of 4×4 cells' average colour, 0-255 a gun. The saving is against today at the same error, interpolated between today's thresholds 8-32.

| Idea | Saving at equal quality |
|---|---|
| keep a pixel's old pen while near (hyst) | 3-28% **worse** than raising the threshold. **Dropped.** |
| cells-average change test alone | 4-12% |
| **codebook of groups (vq)**, a book of 4096 groups both ends keep, a near group sent as its u16 number | **vq@8: 23-56%; vq@12: 34-78%** |

vq@8 by case:

| Case | Saving |
|---|---|
| f8 240×135 | typical 27%, heavy 46%, zoom 37% |
| f8 320×180 | typical 31%, heavy 48% |
| tc16 320×180 | typical 42%, heavy 56% |

The trails come from the threshold videogate raises (up to 32) when the link is short. Heavy f8 240×135 at threshold 32 is 41 KB/s at error 10.5. vq@12 is 27.5 KB/s at error 6.1: a better picture in fewer bytes.

**Unpacking on Falcon-4** (FSBENCH, `results/fsbench-partial.log`; C decoders, except "TD (vid_frame)", which is EVideo's assembly):

| Case | TD (C) | TD (vid_frame) | VQ (C) | DF | L4 |
|---|---|---|---|---|---|
| f8 240×135 typical | 11 ms | 3 ms | 21 ms | 122 ms | 18 ms |
| f8 240×135 heavy | 14 ms | 6 ms | 33 ms | 192 ms | 25 ms |
| f8 320×180 typical | 19 ms | 6 ms | 37 ms | 214 ms | 31 ms |

All are ms a frame. The VQ figures are its own book at threshold 8 (the VQ column of `fsbench-partial.log`). In C, VQ costs about 2× today's C copy. In assembly, like vid_frame (3-4× faster than the C), it would be about 6-12 ms a frame.

The TK/TM screens differ from TD's because a move reads the screen it writes; a real decoder works in the move's direction. VQ's screen differs by design.

## What's next

1. **Run the bench again for the rows still missing:**
   - Falcon-4:65536 tc16 320×180;
   - Falcon-4:256 f8 480×270;
   - ST:low st4 240×135, typical and heavy;
   - ST:mono mono 320×180, typical and heavy.

   The list is `bench.sh` here; each row is `python3 tools/framestudy/fsrun.py WORK MACHINE CASE FMT WxH`.
2. **VQ decode in assembly** (a vid_frame-like loop) in the bench, for the real unpacking cost on Falcon-4 and the 8 MHz ST.
3. **The Gateway's cost:** the nearest-group search on the Pi. Brute force is 4096 × 12 per changed group, too much at 320×180. Measure a bucketed search, the groups by their average colour, in C on a Pi-class core. Target: well under one core at 12.5 fps.
4. **The report** (`docs/FRAMESTUDY.md`) and the proposal to the hub. It should cover:
   - the codebook as a new packet kind EVideo asks for;
   - the change bitmap with it;
   - the cell-average change test, which needs no protocol change, in aeravid.

   **What older versions see:** an older EVideo never asks, so it gets today's V packets. An older Gateway ignores the ask, and EVideo plays its V packets as now. Memory on the Atari: the book is 64 KB for f8, 128 KB for tc16 and 32 KB for st4.
