#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
# The corpus (docs/CORPUS.md) into build/clips/: fetched or made, never committed.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/clips
cd build/clips
[ -s bbb480.webm ] || curl -sSfL -o bbb480.webm \
	"https://upload.wikimedia.org/wikipedia/commons/transcoded/c/c0/Big_Buck_Bunny_4K.webm/Big_Buck_Bunny_4K.webm.480p.vp9.webm"
[ -s zoom.mp4 ] || ffmpeg -v error -y -f lavfi -i "mandelbrot=size=640x360:rate=25" \
	-f lavfi -i "sine=frequency=440:sample_rate=44100" -t 60 -c:v libx264 -preset veryfast \
	-pix_fmt yuv420p -c:a aac -shortest zoom.mp4
ls -l bbb480.webm zoom.mp4
