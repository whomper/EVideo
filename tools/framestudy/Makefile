# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
# FSBENCH.TTP, the frame-coding study's unpacking on the Atari (fsbench.c), 68000 code:
#   make -C tools/framestudy; python3 tools/framestudy/fsrun.py WORK MACHINE CASE FMT WxH
CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
GCCINC  := $(shell $(CC) -print-file-name=include 2>/dev/null)
C       := ../../common
A       := $(C)/atari
CFLAGS  := -m68000 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin -fno-pic -fno-pie \
           -fno-tree-loop-distribute-patterns -fno-store-merging -fdisable-tree-bswap -fno-asynchronous-unwind-tables \
           -ffunction-sections -fdata-sections -Wall -nostdinc -isystem $(GCCINC) -I$(A)/include -I$(A) -I$(C)/src -I../../src -I../../atari
LDFLAGS := -m68000 -nostdlib -static -no-pie -Wl,--emit-relocs -Wl,-T,$(A)/link.ld -Wl,--gc-sections \
           -Wl,--build-id=none -Wl,-z,noexecstack -Wl,--no-warn-rwx-segments
B       := ../../build/framestudy
OBJ     := $(B)/crt0.o $(B)/tos.o $(B)/libc.o $(B)/nf.o $(B)/fsbench.o $(B)/vidcopy.o $(B)/inflate.o $(B)/util.o

all: $(B)/FSBENCH.TTP
$(B)/FSBENCH.TTP: $(B)/fsbench.elf $(C)/tools/elf2tos.py
	python3 $(C)/tools/elf2tos.py $< $@
$(B)/fsbench.elf: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lgcc
$(B)/fsbench.o: fsbench.c | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/%.o: $(C)/src/%.c | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/%.o: $(A)/%.c | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/%.o: $(A)/%.S | $(B)
	$(CC) -m68000 -c -o $@ $<
$(B)/crt0.o: $(A)/crt0.S | $(B)
	$(CC) -m68000 -DSTACK_SIZE=8192 -c -o $@ $<
$(B):
	mkdir -p $@
