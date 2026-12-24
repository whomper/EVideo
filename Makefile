# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
# EVideo.
#   make            binary/evideo.prg: 68000 code for every Atari, on
#                   common's runtime (freestanding; the header written by
#                   common/tools/elf2tos.py)
#   make help       binary/evideo.hyp and .REF from docs/GUIDE.md (HCP=path to
#                   hcp: common/tools/build-hcp.sh DIR)
#   make dist       dist/evideo-x.y.zip and evideo-x.y-firebee.zip, as on the Releases page
#                   (each with its vdec.ovl, make ovl, and tls.ovl and cacert.pem
#                   for Direct's https, tls060.ovl the 68060's beside them in the
#                   standard zip: the FireBee's its own ColdFire builds)
#   make test       the stream's reader (src/avs.c, under ASan, against
#                   aeravid's streams and damaged ones); the video kept in
#                   memory (src/vidcache.c, under ASan); the Gateway's
#                   video service on this computer: aeravid against
#                   vidbench's videnc.py (needs ffmpeg, numpy and Pillow)
#                   and videogate with a stand-in yt-dlp (ffmpeg); the
#                   68000 build's odd accesses (common's oddaccess.py)
#   make PROFILE=20 build/atari-prof/evideo.prg   the speed rig's build (tests/hatari/speed.py)
CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
GCCINC  := $(shell $(CC) -print-file-name=include 2>/dev/null)
B       := build
H       := $(B)/host
O       := $(B)/atari
INC     := -Isrc -Iui -Iatari -Icommon/src -Icommon/atari -Icommon/ui -Icommon/third_party/tjpgd \
           -Icommon/third_party/nsgif/include -DPIC_NO_GIF
CFLAGS  := -m68000 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin -fno-pic -fno-pie \
           -fno-tree-loop-distribute-patterns -fno-store-merging -fdisable-tree-bswap \
           -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -Wall -Wno-pointer-sign \
           -nostdinc -isystem $(GCCINC) -Icommon/atari/include $(INC)
OWNWARN := -Wextra -Wno-unused-parameter -Werror
# make PROFILE=20 build/atari-prof/evideo.prg: the speed rig's build (gem.c's
# AESGAP lines for stretches of 20 ms or more), apart from the release's
ifneq ($(PROFILE),)
O       := $(B)/atari-prof
CFLAGS  += -DAES_PROFILE=$(PROFILE)
endif
LDFLAGS := -m68000 -nostdlib -static -no-pie -Wl,--emit-relocs -Wl,-T,common/atari/link.ld \
           -Wl,--gc-sections -Wl,--build-id=none -Wl,-z,noexecstack -Wl,--no-warn-rwx-segments

OWN     := main draw prefs urldlg strip player about evlog vfile perfwin vsound vlib direct
OWNA    := plat_tos hwpal
OWNS    := avs vidcache autofit udpring
CSRC    := util futil conn charset bidi dirlist medialib libjf json http scrfmt inflate pic png jpegdc ovl resamp g711 urlhist
CATARI  := libc tos gem crash net_tos sting vidcopy_cf vidtile bigbuf snd feed term sndvol tls_ovl dirread
CUI     := mbar alert dialog field clip text settings dlgbuild popup click busy picpens eye av aboutbox aboutline help transport cpucheck filepick fsel loadwin libwin libgem tcpix tcyuv tcyuv8 urlrows
# (common's backrun.c once synced: EVideo's main.c has a stand-in before it)
CUI     += $(if $(wildcard common/ui/backrun.c),backrun)
SNDOBJ  := $(O)/feed_s.o $(O)/sndxb.o $(O)/feedxb.o
# FB=1 (make fb, through mkfirebee): the FireBee's sound, the XBIOS's calls
# alone (sndfb.c as the whole of it, SND_XB_ONLY) and the tick from GEM's
# turns (feedfb.c): no Timer A, no feed.S, as EPlay's FireBee edition
ifneq ($(FB),)
CATARI  := $(filter-out snd feed,$(CATARI)) sndfb feedfb
CFLAGS  += -DSND_XB_ONLY
SNDOBJ  :=
endif
OBJS    := $(O)/crt0.o $(O)/nf.o $(O)/crash_s.o $(O)/sting_s.o $(O)/vidcopy_s.o $(O)/tcyuv_s.o $(SNDOBJ) \
           $(addprefix $(O)/,$(addsuffix .o,$(OWN) $(OWNA) $(OWNS) $(CSRC) $(CATARI) $(CUI))) $(O)/gem_emu.o $(O)/tjpgd.o \
           $(O)/vdec_imports.o
HDRS    := $(wildcard src/*.h ui/*.h atari/*.h common/src/*.h common/atari/*.h common/atari/include/*.h common/ui/*.h)

all: binary/evideo.prg

# PRGFLAGS 0x17 (as EPlay's: common's README, memory protection): fast load, the program and its memory in
# Alt/TT RAM where there is some (a TT's, an accelerated Falcon's: until 1.0 EVideo's code, tables and
# memory were all in the slow ST RAM there), and Global, for the sound's Timer A tick, an interrupt of its own
PRGFLAGS ?= 0x17
export PRGFLAGS
binary/evideo.prg: $(O)/evideo.elf common/tools/elf2tos.py | binary
	python3 common/tools/elf2tos.py $< $@
$(O)/evideo.prg: $(O)/evideo.elf common/tools/elf2tos.py
	python3 common/tools/elf2tos.py $< $@
VERSION_STR := $(shell cat VERSION)
$(O)/version.c: FORCE | $(O)
	@printf '/* written by the Makefile: do not edit */\nconst char app_version[] = "%s";\n' "$(VERSION_STR)" > $@.new
	@if cmp -s $@.new $@; then rm $@.new; else mv $@.new $@; fi
FORCE:
$(O)/version.o: $(O)/version.c
	$(CC) $(CFLAGS) -c -o $@ $<
$(O)/evideo.elf: $(OBJS) $(O)/version.o common/atari/link.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(O)/version.o -lgcc
$(O)/%.o: ui/%.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) $(OWNWARN) -c -o $@ $<
$(O)/%.o: atari/%.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) $(OWNWARN) -c -o $@ $<
$(O)/%.o: src/%.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) $(OWNWARN) -c -o $@ $<
$(O)/%.o: common/src/%.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<
$(O)/%.o: common/atari/%.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<
$(O)/%.o: common/ui/%.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<
# the sound through the XBIOS's calls alone (a Milan's, a Vampire's; the
# FireBee's edition the same): sndfb.c and feedfb.c built again beside
# snd.c and feed.c, as EPlay builds them
$(O)/sndxb.o: common/atari/sndfb.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) -DSND_XB_IN -c -o $@ $<
$(O)/feedxb.o: common/atari/feedfb.c $(HDRS) | $(O)
	$(CC) $(CFLAGS) -DFEED_XB_IN -c -o $@ $<
# VDEC.OVL's calls into the program, as common/vdecovl's build lists them
# (mkovl.py: its CRC checked when the overlay is loaded, direct.c)
# (a rule only while it is missing: mkfirebee.py's make -n -B would list
# the overlays' whole build among the program's commands)
VDECIMP := common/vdecovl/build/vdec_imports.c
ifeq ($(wildcard $(VDECIMP)),)
$(VDECIMP):
	$(MAKE) -C common/vdecovl
endif
$(O)/vdec_imports.o: $(VDECIMP) | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<
$(O)/tjpgd.o: common/third_party/tjpgd/tjpgd.c | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<
$(O)/crt0.o: common/atari/crt0.S | $(O)
	$(CC) -m68000 -c -o $@ $<
$(O)/nf.o: common/atari/nf.S | $(O)
	$(CC) -m68000 -c -o $@ $<
# (common's tcyuv's rows on a 68020 or better and the ColdFire: Direct's)
$(O)/tcyuv_s.o: common/ui/tcyuv_s.S | $(O)
	$(CC) -m68000 -c -o $@ $<
$(O)/%_s.o: common/atari/%.S | $(O)
	$(CC) -m68000 -c -o $@ $<
$(O) $(H) binary:
	mkdir -p $@

# evideo.hyp from docs/GUIDE.md with the family's front page (docs/front.json,
# common/tools/helpfront.py; the banner common/help/EVIDEO.IMG is AERA-Atari's),
# and evideo.ref, its pages' names (the guidelines, 4.3)
HCP     ?= hcp
help: binary/evideo.hyp
binary/evideo.hyp: docs/GUIDE.md common/tools/mkhelp.py VERSION docs/front.json docs/help/WINDOW.IMG \
                   common/help/EVIDEO.IMG common/tools/helpfront.py common/tools/gemimg.py | binary
	mkdir -p $(B)/help
	python3 common/tools/mkhelp.py docs/GUIDE.md VERSION $(B)/help/evideo.stg --database "EVideo - videos on every Atari" --subject Video
	python3 common/tools/helpfront.py page docs/front.json $(B)/help/evideo.stg $(B)/help/evideo.stg
	$(HCP) -q -o $@ $(B)/help/evideo.stg >/dev/null
	test -s binary/evideo.ref

# the FireBee's edition (the guidelines, 7.4): the same rules built for its
# ColdFire by common's mkfirebee.py (-mcpu=5475; vidcopy_cf.c for the frames)
fb: binary/evideofb.prg
binary/evideofb.prg: $(O)/evideo.elf common/tools/mkfirebee.py | binary
	python3 common/tools/mkfirebee.py --elf $(O)/evideo.elf --make "FB=1" --outdir $(B)/cf/ $@

# VDEC.OVL, the Direct route's decoder (common/vdecovl, decided 8 Dec 2026):
# built from common's sources and checked against its SUMS (the same bytes
# from the same commit); vdec.ovl the standard package's (a 68060, a 68040,
# the V4SA's 68080), vdecfb.ovl the FireBee's, each shipped as vdec.ovl
ovl: binary/vdec.ovl binary/vdecfb.ovl
binary/vdec.ovl binary/vdecfb.ovl &: FORCE | binary
	$(MAKE) -C common/vdecovl check
	cp common/vdecovl/build/vdec.ovl binary/vdec.ovl
	cp common/vdecovl/build/vdecfb.ovl binary/vdecfb.ovl

# what the Releases page has, and nothing else (the guidelines, 7.4: a file
# that isn't a zip turns off EUpdate's unpacking): evideo-x.y.zip and
# evideo-x.y-firebee.zip, the FireBee's, the same names (its evideo.prg the
# ColdFire build)
DIST    := binary/evideo.prg binary/evideo.hyp binary/evideo.ref
ICONS   := icons/evideo.rsc icons/evideonv.rsc icons/evideo.icn icons/evideomk.icn
dist: all fb help ovl
	rm -rf dist
	mkdir -p dist/zip/icons dist/zipfb/icons
	cp $(DIST) dist/zip/
	cp binary/vdec.ovl dist/zip/vdec.ovl
	cp common/tlsovl/tls.ovl dist/zip/tls.ovl
	cp common/tlsovl/tls060.ovl dist/zip/tls060.ovl
	cp common/certs/CACERT.PEM dist/zip/cacert.pem
	cp $(ICONS) dist/zip/icons/
	cp binary/evideofb.prg dist/zipfb/evideo.prg
	cp binary/vdecfb.ovl dist/zipfb/vdec.ovl
	cp common/tlsovl/tlsfb.ovl dist/zipfb/tls.ovl
	cp common/certs/CACERT.PEM dist/zipfb/cacert.pem
	cp binary/evideo.hyp binary/evideo.ref dist/zipfb/
	cp $(ICONS) dist/zipfb/icons/
	cd dist/zip && zip -q -9 -r ../evideo-$(VERSION_STR).zip .
	cd dist/zipfb && zip -q -9 -r ../evideo-$(VERSION_STR)-firebee.zip .
	rm -rf dist/zip dist/zipfb
	@# every name in lowercase (the guidelines, 6.6): the files and the zips'
	@bad=$$( (ls dist; unzip -Z1 dist/evideo-$(VERSION_STR).zip; unzip -Z1 dist/evideo-$(VERSION_STR)-firebee.zip) | grep '[A-Z]' ); \
	if [ -n "$$bad" ]; then echo "make dist: a capital in a released name: $$bad"; exit 1; fi

$(H)/aeravid: video/aeravid.c | $(H)
	cc -O2 -Wall -Wextra -Werror -o $@ $<
$(H)/aeravid-asan: video/aeravid.c | $(H)
	cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $<
$(H)/test_avs: tests/host/test_avs.c src/avs.c src/avs.h | $(H)
	cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -o $@ tests/host/test_avs.c src/avs.c

$(H)/test_vidcache: tests/host/test_vidcache.c src/vidcache.c src/vidcache.h | $(H)
	cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -o $@ tests/host/test_vidcache.c src/vidcache.c

$(H)/test_udpring: tests/host/test_udpring.c src/udpring.c src/udpring.h | $(H)
	cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -o $@ tests/host/test_udpring.c src/udpring.c

$(H)/test_autofit: tests/host/test_autofit.c src/autofit.c src/autofit.h | $(H)
	cc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -o $@ tests/host/test_autofit.c src/autofit.c
test: $(H)/aeravid $(H)/aeravid-asan $(H)/test_avs $(H)/test_vidcache $(H)/test_autofit $(H)/test_udpring
	$(H)/test_vidcache
	$(H)/test_udpring
	$(H)/test_autofit
	python3 video/test_aeravid.py $(H)/aeravid-asan
	python3 tests/host/test_avs.py $(H)/test_avs $(H)/aeravid
	python3 video/test_videogate.py $(H)/aeravid
	@if [ -f $(O)/evideo.elf ]; then python3 common/tools/oddaccess.py $(O)/evideo.elf; fi

clean:
	rm -rf $(B) binary
.PHONY: all test clean help dist fb ovl FORCE
