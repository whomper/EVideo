/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * test_autofit.c - Auto's choice (src/autofit.c) on the host: a stock
 * Falcon on 256 colours where 320x200 at 25 a second takes about 60 % of
 * the processor (measured at 160x96, 12.5), a link too slow for it,
 * a machine already over, Settings holding one of the two, a screen too
 * small, and nothing that fits.
 */
#include <stdio.h>
#include <string.h>
#include "autofit.h"

static int fails, checks;

static void check(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

static AF_IN base(void)
{
	AF_IN in;
	int s;
	memset(&in, 0, sizeof(in));
	in.size = 1;			/* 160x96 */
	in.fps = 3;			/* 12.5 */
	in.cpu = 900;			/* 9 %: 1.8 the sound and the strip, 7.2 what grows */
	in.var = 720;
	in.bps = 12000;			/* a second of video's bytes at 160x96, 12.5 */
	in.link = 400000;
	in.shown = 75;
	in.due = 75;
	in.late = 0;
	for (s = 1; s <= 4; s++)
		in.fits[s] = s < 4;	/* (640x400 not on a 640x480 desk with its window's borders) */
	return in;
}

static int is(const AF_IN *in, int s, int f)
{
	int gs, gf;
	af_choose(in, &gs, &gf);
	if (gs != s || gf != f)
		printf("  chose %dx%d at %s, not %dx%d at %s\n", af_w[gs], af_h[gs], af_fps_words[gf], af_w[s], af_h[s],
		       af_fps_words[f]);
	return gs == s && gf == f;
}

int main(void)
{
	AF_IN in = base();
	check(af_cost(3, 4) == af_cost(1, 3) * 1000 / 120 || af_cost(3, 4) > af_cost(1, 3) * 8,
	      "costs: 320x200 at 25 a second over eight times 160x96 at 12.5");
	check(is(&in, 3, 4), "the stock Falcon measured at 160x96, 12.5: 320x200 at 25 (about 62 %)");
	in.link = 60000;		/* (about 59 KB/s: a slow NetUSBee) */
	check(is(&in, 3, 2), "a link of 59 KB/s: 320x200 at 10 (its stream 39 KB/s, within four fifths of it; at 12.5 it is 49)");
	in = base();
	in.link = 0;
	check(is(&in, 3, 4), "no link measured yet: the processor alone decides");
	in = base();
	in.cpu = 1500, in.var = 1300;	/* (a slower machine: 15 %) */
	check(is(&in, 2, 4), "15 % at 160x96, 12.5: 240x144 at 25 (about 61 %; 320x200 at 25 would be 110 %)");
	in = base();
	in.size = 3, in.fps = 4, in.cpu = 9500, in.var = 9000, in.bps = 100000;
	check(is(&in, 2, 4), "over at 320x200, 25 (95 %): the largest smaller one, 240x144 at 25");
	in = base();
	in.size = 3, in.fps = 4, in.cpu = 6000, in.var = 5000, in.late = 20, in.bps = 100000;
	{
		int s, f;
		af_choose(&in, &s, &f);
		check(af_cost(s, f) < af_cost(3, 4), "a tenth of the frames late at 60 %: something smaller");
	}
	in = base();
	in.fixed_fps = 3, in.fps = 3;
	check(is(&in, 3, 3), "the rate held at 12.5 by Settings: the size alone Auto's, 320x200");
	in = base();
	in.fixed_size = 2, in.size = 2, in.cpu = 900, in.var = 720 * 2;	/* (240x144 measured) */
	in.var = 1600, in.cpu = 1800;
	check(is(&in, 2, 4), "the size held at 240x144 by Settings: its rate Auto's, 25");
	in = base();
	in.fits[3] = 0;
	check(is(&in, 2, 4), "320x200 not on the screen: 240x144 at 25");
	in = base();
	in.cpu = 9900, in.var = 9800;
	check(is(&in, 1, 1), "nothing fits: the least, 160x96 at 6.25");
	in = base();
	in.size = 3, in.fps = 4, in.cpu = 6200, in.var = 5900, in.bps = 100000;
	check(is(&in, 3, 4), "measured at 320x200, 25 at 62 %: stays there");
	in = base();
	in.size = 2, in.fps = 4, in.cpu = 7200, in.var = 6800, in.bps = 50000, in.shown = 150, in.due = 150;
	in.underruns = 3;		/* (a stock Falcon at 240x144, 25: 72 %, the sound crackling) */
	{
		int s, f;
		af_choose(&in, &s, &f);
		check(af_cost(s, f) < af_cost(2, 4), "the sound short at 72 %: something smaller");
	}
	in = base();
	in.shown = 36, in.due = 75;	/* (the stream slower than it plays: the clock waited) */
	check(is(&in, 1, 2), "36 frames of 75 due at 160x96, 12.5: smaller, 160x96 at 10");
	printf("autofit: %s, %d of %d checks\n", fails ? "FAILED" : "all passed", checks - fails, checks);
	return fails ? 1 : 0;
}
