#!/bin/sh
# VDEC.OVL's objects, freestanding: build.sh CPUFLAGS OUTDIR (FFSRC, COMMON, MUSL set)
V=$(cd "$(dirname "$0")" && pwd); F=$FFSRC; C=$COMMON; M=$MUSL; O=$2
GI=$(m68k-linux-gnu-gcc -print-file-name=include)
mkdir -p $O
BASE="$1 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-common -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns -nostdinc -isystem $GI"
FF="$BASE -I$V/include -I$C/atari/include -I$V/ffconfig -I$F -include vdec_libc.h -DHAVE_AV_CONFIG_H -std=c17"
export BASE FF F O
cat $V/srcs.txt | xargs -P4 -I{} sh -c 'o=$O/$(echo {} | tr / _ | sed "s/\.c$/.o/"); m68k-linux-gnu-gcc $FF -w -c $F/{} -o $o 2> $o.err || echo "FAIL {}"'
m68k-linux-gnu-gcc $FF -Wall -Wno-unused-variable -c $V/vdec.c -o $O/vdec.o || echo "FAIL vdec.c"
m68k-linux-gnu-gcc $FF -DVDECOVL_VERSION=\"$(cat $V/VERSION 2>/dev/null || echo 0.0)\" -Wall -c $V/head.c -o $O/head.o || echo "FAIL head.c"
m68k-linux-gnu-gcc $BASE -I$V/include -I$C/atari/include -Wall -c $V/vdec_libc.c -o $O/vdec_libc.o || echo "FAIL vdec_libc.c"
m68k-linux-gnu-gcc $BASE -Wall -c $C/atari/ll64.c -o $O/ll64.o || echo "FAIL ll64.c"
for f in $V/libm/*.c; do m68k-linux-gnu-gcc $BASE -fno-math-errno -I$M/src/include -I$M/src/internal -I$V/libm -I$M/arch/m68k -I$M/arch/generic -I$M/include -std=c99 -w -c $f -o $O/m_$(basename ${f%.c}).o || echo "FAIL $f"; done
