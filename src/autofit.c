/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * autofit.c - Auto's next step in the picture's size and rate (autofit.h).
 */
#include "autofit.h"

const short af_w[AF_SIZES] = { 0, 160, 240, 320, 480, 640 }, af_h[AF_SIZES] = { 0, 96, 144, 200, 300, 400 };
const char *const af_fps_words[5] = { "", "6.25", "10", "12.5", "25" };

long af_cost(int s, int f)
{
	static const short f100[5] = { 0, 625, 1000, 1250, 2500 };
	return (long)af_w[s] * af_h[s] / 64 * f100[f] / 625;
}

/* s and f a step Auto may take: open in Settings, on the screen, under the ceiling */
static int open_(const AF_IN *in, int s, int f)
{
	if (s < 1 || s >= AF_SIZES || f < 1 || f > 4 || !in->fits[s])
		return 0;
	if ((in->fixed_size && s != in->fixed_size) || (in->fixed_fps && f != in->fixed_fps))
		return 0;
	return !in->ceiling || af_cost(s, f) < in->ceiling;
}

int af_step(const AF_IN *in, int *size, int *fps, long *ceiling)
{
	long c0 = af_cost(in->size, in->fps), fix = in->cpu - in->var;
	/* (too much: frames late or missing, the sound short; the processor
	   busy alone isn't, decided 10 Dec 2026) */
	int over = in->late * 10 > in->shown || (in->due && in->shown * 10 < in->due * 9) || in->underruns > 0;
	int i, bs = in->size, bf = in->fps;
	long bc = 0;
	if (fix < 0)
		fix = 0;
	*ceiling = in->ceiling;
	if (over) {
		/* down: the smaller cut of one size or one rate */
		static const int ds[2] = { 0, -1 }, df[2] = { -1, 0 };
		*ceiling = c0;
		for (i = 0; i < 2; i++) {
			int s = in->size + ds[i], f = in->fps + df[i];
			long c;
			if (!open_(in, s, f))
				continue;
			c = af_cost(s, f);
			if (c > bc) {
				bs = s, bf = f, bc = c;
			}
		}
	} else {
		/* up: the cheaper of one size or one rate that fits */
		static const int us[2] = { 0, 1 }, uf[2] = { 1, 0 };
		for (i = 0; i < 2; i++) {
			int s = in->size + us[i], f = in->fps + uf[i];
			long c;
			if (!open_(in, s, f))
				continue;
			c = af_cost(s, f);
			if (fix + in->var * c / c0 > AF_CPU * 100L)
				continue;
			if (in->kbs > 0 && in->link > 0 && in->kbs * c / c0 > in->link * 4 / 5)
				continue;	/* (its stream more than the network brings) */
			if (!bc || c < bc) {
				bs = s, bf = f, bc = c;
			}
		}
	}
	*size = bs;
	*fps = bf;
	return over;
}
