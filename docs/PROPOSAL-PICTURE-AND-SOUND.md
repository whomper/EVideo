# Proposal: a better picture and cheaper sound (for the decision of 1 Jan 2027)

Measured in Hatari and on the host, 23 Dec 2026: [FRAMESTUDY.md](FRAMESTUDY.md) section 7. Nothing is built.
Everything below is for the 68000 to Falcon family; none of it is timed on real hardware.

## 1. A palette for each scene (look; no new format)

- **Problem:** the palette is chosen once, from the stream's first frame. Where that frame is not like the rest
  (a dark title, a fade, a stream started in a scene) the picture is in the wrong colours: error 24-65, against
  2.1-8.7 with a palette for each scene. On an ordinary stretch: 5.4 against 2.1 (256 colours), 13.1 against 8.1
  (16 colours). It is larger than any other error in the study.
- **Change:** the Gateway looks 2 s ahead (it already holds that lead), makes a palette from the window and puts it in
  where it is 25% nearer the film: 7-12 changes a minute, within 0.3-1.8 of the best case. A change costs 0.2-2.3 KB.
- **Work:** Gateway (videogate and aeravid), and in EVideo clearing the codebook at a palette change and keeping a
  palette with each kept picture. Hatari check that a change doesn't flash.
- **Decide:** that the palette follows the scenes. Recommended; it comes first.

## 2. 8×8 tiles in a book (a new packet kind)

- **Idea:** from the STV format. A tile is the dither's period twice over, so a book tile keeps its dither wherever it
  is put, and one number covers 64 pixels, not 16.
- **Gain:** at the same error, 18-74% fewer bytes in 16 colours at every quality, and in 256 colours a third to two
  thirds fewer, except 12-18% more at the very highest quality of an ordinary film.
- **Cost:** unpacking is 1.1-1.6 times the groups' book (Falcon-4, 256 colours: 8-13 ms a frame; ST, 16 colours: 22-35 ms; a
  frame is 80 ms) with MOVEP, 1.4-1.5 times that with byte writes (060, ColdFire). The Gateway's search is under 1.1 ms
  a frame on this host (bucketed).
- **Work:** a tile decoder beside `vid_frame` in common (through the hub), the tile coder in aeravid, a packet kind EVideo
  asks for (older programs unchanged), the book replayed at jumps.
- **Decide:** the format, and whether the 256-colour highest-quality loss matters (the Gateway can keep the groups' book
  there). Recommended after 1, to be built behind a setting.

## 3. Sound

- **Cost today:** the 12-bit default is unpacked into a 16-bit stereo ring, 4 bytes a sample.
- **Measured:** noise against 12-bit linear: 8-bit linear +24 dB, Compact (u-law) +14 dB (and 4.5 dB better on quiet
  passages). Noise shaping the 8-bit stream makes it worse at 12.3 kHz; Compact costs as much processor as 12-bit.
- **Left:** 8-bit straight to the DMA (about half the sound's time in Hatari, +24 dB noise: for the owner's ears), or an
  assembly unpack (about a fifth off; small).
- **Decide:** keep 12-bit as the default (recommended) and say so; or offer 8-bit direct as a stated trade on slow machines.

## Order and what is not known

1. Palette (Gateway first; the EVideo part small). 2. Tiles. 3. Sound as decided.
Not measured: how a palette change looks, the eye on tiles (the error is the study's measure), jumps with tiles,
unpacking on the 060 and ColdFire. Each is checked before its part is built.

**Decided 24 Dec 2026:** part 1 (palette per scene) yes; part 2 (8x8 tiles) yes, behind a setting, after part 1, the gauge choosing where they suit; part 3: the 12-bit stays the default and there is no 8-bit direct step. Palette and tiles ship together.
