/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * resamp.h - signed 16-bit sound at one rate made another, stereo: a
 * file's 44.1 or 48 kHz (Direct's, VDEC.OVL's AAC) at the rate the
 * machine's DMA plays (the Falcon's 49170, 24585 ...). Linear between
 * neighbours, in 16.16 steps, mono made stereo; the place kept from one
 * piece to the next, so pieces join without a click.
 */
#ifndef RESAMP_H
#define RESAMP_H

typedef struct {
	unsigned long step;	/* input frames an output frame, 16.16, and what that leaves */
	unsigned long rem, out, err;	/* (rem of out a step, err gathered: the place exact over hours) */
	unsigned long pos;	/* the next output's place: 0 the last frame kept, 1.0 the piece's first */
	int ch;			/* the input's channels, 1 or 2 */
	int have;		/* last holds a frame */
	short last[2];		/* the frame before the piece */
} RESAMP;

/* rates from 1 to 65535 */
void rs_init(RESAMP *r, long in_rate, long out_rate, int channels);
/* the most frames rs_run makes of n (up to 32768) */
long rs_most(const RESAMP *r, long n);
/* n frames (ch samples each, interleaved) made stereo frames at out
   (rs_most(r, n) of room): how many */
long rs_run(RESAMP *r, const short *in, long n, short *out);

#endif
