/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * resamp.c - resamp.h: each output frame between the two input frames
 * either side of its place, weighed by where it falls (15 bits of the
 * fraction: the difference of two samples times it fits in 32 bits); the
 * step's part under 1/65536 gathered apart and added when it makes one, so
 * the place never drifts from the rates' own ratio.
 */
#include "resamp.h"

void rs_init(RESAMP *r, long in_rate, long out_rate, int channels)
{
	/* (in << 16) / out in 32 bits: no 64-bit division, which libgcc gives
	   the 68000 program as the 68020's divu.l to two registers (a 68000
	   can't run it, a 68060 traps it); rates under 65536 */
	unsigned long in = (unsigned long)in_rate, out = (unsigned long)out_rate, q = in / out, f = (in % out) << 16;
	r->step = (q << 16) + f / out;
	r->rem = f % out;
	r->out = out;
	r->err = 0;
	if (!r->step)
		r->step = 1;
	r->pos = 0x10000UL;	/* (the first output on the first frame itself) */
	r->ch = channels == 1 ? 1 : 2;
	r->have = 0;
	r->last[0] = r->last[1] = 0;
}

long rs_most(const RESAMP *r, long n)
{
	/* (n of 32768 frames at most a piece: n << 16 in 32 bits) */
	return (long)((((unsigned long)n << 16) + 0x10000UL) / r->step) + 2;
}

long rs_run(RESAMP *r, const short *in, long n, short *out)
{
	unsigned long pos = r->pos, step = r->step, end, err = r->err, rem = r->rem, out_rate = r->out;
	long k = 0;
	int c, ch = r->ch;
	if (n <= 0)
		return 0;
	if (!r->have) {
		r->last[0] = in[0];
		r->last[1] = in[ch - 1];
		r->have = 1;
	}
	/* the frames as one row: [0] the last kept, [1..n] the piece's; an
	   output at pos needs pos's frame and the next, so pos < n << 16 */
	end = (unsigned long)n << 16;
	while (pos < end) {
		unsigned long i = pos >> 16;
		long f = (long)((pos & 0xffffUL) >> 1);
		for (c = 0; c < 2; c++) {
			int cc = ch == 1 ? 0 : c;
			long a = i ? in[(i - 1) * ch + cc] : r->last[cc], b = in[i * ch + cc];
			out[k * 2 + c] = (short)(a + (((b - a) * f) >> 15));
		}
		k++;
		pos += step;
		err += rem;
		if (err >= out_rate) {
			err -= out_rate;
			pos++;
		}
	}
	r->pos = pos - end;
	r->err = err;
	r->last[0] = in[(n - 1) * ch];
	r->last[1] = in[(n - 1) * ch + ch - 1];
	return k;
}
