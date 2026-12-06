# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
# EVideo.
#   make            the Atari program (binary/; phase 0.2, docs/DESIGN.md)
#   make test       the stream's reader (src/avs.c, under ASan, against
#                   aeravid's streams and damaged ones); the Gateway's
#                   video service on this computer: aeravid
#                   against vidbench's videnc.py (needs ffmpeg, numpy and
#                   Pillow) and videogate with a stand-in yt-dlp (ffmpeg)
B      := build
H      := $(B)/host

all:
	@echo "EVideo: no Atari program yet (phase 0.2 under way)"

$(H)/aeravid: video/aeravid.c | $(H)
	cc -O2 -Wall -Wextra -Werror -o $@ $<
$(H)/aeravid-asan: video/aeravid.c | $(H)
	cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $<
$(H)/test_avs: tests/host/test_avs.c src/avs.c src/avs.h | $(H)
	cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -o $@ tests/host/test_avs.c src/avs.c
$(H):
	mkdir -p $@

test: $(H)/aeravid $(H)/aeravid-asan $(H)/test_avs
	python3 video/test_aeravid.py $(H)/aeravid-asan
	python3 tests/host/test_avs.py $(H)/test_avs $(H)/aeravid
	python3 video/test_videogate.py $(H)/aeravid

.PHONY: all test
