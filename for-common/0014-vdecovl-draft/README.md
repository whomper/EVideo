<!-- SPDX-License-Identifier: GPL-2.0-or-later
     Copyright (C) 2026 AERA | Erez Yaary -->
# VDEC.OVL, a draft (not yet a patch)

EVideo's Direct (decided 8 Dec 2026): FFmpeg 7.1's MOV demuxer, H.264 and
AAC decoders in an overlay, for common/vdecovl/ once the hub takes it. Kept
here so the work outlives a session; the patch proper comes with
common/third_party/ffmpeg (the 400 files of `ffiles.txt`, 5.7 MB, from
FFmpeg's tag n7.1), the host test and a Makefile.

State (8 Dec 2026):

- `build.sh CPUFLAGS OUTDIR` compiles FFmpeg's 148 files (`srcs.txt`),
  `vdec.c`, `head.c`, `vdec_libc.c`, common's `atari/ll64.c` and musl
  1.2.5's maths (`libm/`: musl's files as they are, MIT) freestanding:
  `-nostdinc` with common's `atari/include` and `include/` here,
  `ffconfig/config.h` from FFmpeg's configure (below) with the operating
  system's and libm's HAVE_ set 0 by hand.
- Linked with `ovl.ld` (tlsovl's, each part's end at 32) and made by
  `tools/mkovl.py --tag VDCI --list vdec_imports`: vdec060.ovl (-m68060),
  vdecfb.ovl (-mcpu=5475), vdec040.ovl (-m68040, the V4SA's too); 1.49 to
  1.57 MB of text, 386 KB of BSS, 24 imports, all common libc's.
- `tests/test_vdec.c`, under qemu-m68k -cpu m68060, cfv4e and m68040, loads
  each with src/ovl.c and its imports: a 10 s 256x144 H.264 + AAC clip gives
  the host's 250 pictures byte for byte and its 882,688 samples exactly.
  FFmpeg's own decoder (the ffmpeg program) gives the same pictures, and
  samples at most 1 apart (143 of them).

FFmpeg's configure for the m68k build (FFmpeg's tree at n7.1):

    configure --enable-cross-compile --cross-prefix=m68k-linux-gnu- --arch=m68k --cpu=68060 --target-os=none
      --disable-everything --disable-programs --disable-doc --disable-network --disable-pthreads
      --disable-w32threads --disable-os2threads --disable-avdevice --disable-avfilter --disable-swresample
      --disable-swscale --disable-postproc --disable-iconv --disable-zlib --disable-bzlib --disable-lzma
      --disable-asm --disable-debug --disable-runtime-cpudetect --disable-protocols --disable-hwaccels
      --disable-faan --disable-iamf --enable-decoder=h264,aac --enable-demuxer=mov --enable-parser=h264,aac

One change to FFmpeg: libavutil/tx_template.c's power-of-two tables cut
to 2048 (from 2^21: 17 MB of BSS); AAC's decoder sets up its transforms
(96 to 1024, SBR's 64 and 32) at open, whatever the stream.
