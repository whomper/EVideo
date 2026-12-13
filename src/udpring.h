/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * udpring.h - a UDP stream put back in order (docs/UDP.md 3): each
 * datagram's bytes kept at their place in the stream, in a window of the
 * bytes past what has been taken; the bytes up to the first gap taken out
 * in order, as a TCP stream's would be read. Plain C, no TOS: player.c
 * feeds it, tests/host/test_udpring.c checks it.
 */
#ifndef UDPRING_H
#define UDPRING_H

#define UR_PIECES 48		/* runs of bytes held past a gap (each datagram's, merged) */

typedef struct {
	unsigned char *hold;	/* the window: the byte at offset o at hold[o % size] */
	long size;
	unsigned long next;	/* the stream's offset taken up to */
	int np;
	struct {
		unsigned long off;
		long len;
	} p[UR_PIECES];		/* the runs held, in order, none touching another */
} UDPR;

void ur_init(UDPR *r, unsigned char *mem, long size, unsigned long next);
/* n bytes at the stream's offset off: 0 kept (some of them at least), 1 none
   new (all taken or held already), -1 none kept (past the window, or the runs
   full: asked again later) */
int ur_put(UDPR *r, unsigned long off, const unsigned char *d, long n);
/* the bytes from next up to the first gap, at most max, into out: how many */
long ur_take(UDPR *r, unsigned char *out, long max);
/* the first gap: its length from next (*off = next), 0 when nothing is held
   past one (all that came was taken, or nothing came) */
long ur_gap(const UDPR *r, unsigned long *off);
/* the bytes held past next */
long ur_held(const UDPR *r);

#endif
