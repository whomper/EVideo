/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * autofit.c - Auto's choice of the picture's size and rate (autofit.h).
 */
#include "autofit.h"

const short af_w[5] = { 0, 160, 240, 320, 640 }, af_h[5] = { 0, 96, 144, 200, 400 };
const char *const af_fps_words[5] = { "", "6.25", "10", "12.5", "25" };

long af_cost(int s, int f)
{
	static const short f100[5] = { 0, 625, 1000, 1250, 2500 };
	return (long)af_w[s] * af_h[s] / 64 * f100[f] / 625;
}

void af_choose(const AF_IN *in, int *size, int *fps)
{
	long c0 = af_cost(in->size, in->fps), bc = 0, fix = in->cpu - in->var;
	int s, f, bs = 0, bf = 0;
	/* too much: frames late, or not shown as the stream came slower than
	   it plays (the clock waits for it), the sound short, the processor full */
	int over = in->late * 10 > in->shown || (in->due && in->shown * 10 < in->due * 9) || in->underruns > 0 ||
		   in->cpu > 8500;
	if (fix < 0)
		fix = 0;
	for (s = 1; s <= 4; s++) {
		if ((in->fixed_size && s != in->fixed_size) || !in->fits[s])
			continue;
		for (f = 1; f <= 4; f++) {
			long c = af_cost(s, f);
			if ((in->fixed_fps && f != in->fixed_fps) || (over && c >= c0))
				continue;
			if (fix + in->var * c / c0 > AF_CPU * 100L)
				continue;
			if (in->link && in->bps && in->bps / 16 * c / c0 > in->link / 16 * 4 / 5)
				continue;
			if (c > bc || (c == bc && s > bs)) {
				bs = s;
				bf = f;
				bc = c;
			}
		}
	}
	if (!bs) {
		/* nothing fits: the least Settings leaves open */
		bs = in->fixed_size ? in->fixed_size : 1;
		bf = in->fixed_fps ? in->fixed_fps : 1;
	}
	*size = bs;
	*fps = bf;
}
