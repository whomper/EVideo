/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * test_autofit.c - Auto's steps (src/autofit.c) on the host: up one size
 * or one rate, the cheaper that fits; down at once when too much, the
 * smaller cut; never back up to a step that was too much; Settings holding
 * one of the two; the screen's room; the climb of a fast Falcon from
 * 160x96 at 12.5 to 320x200 at 25.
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

static AF_IN base(int s, int f, long cpu, long var)
{
	AF_IN in;
	int i;
	memset(&in, 0, sizeof(in));
	in.size = s;
	in.fps = f;
	in.cpu = cpu;
	in.var = var;
	in.shown = in.due = 75;
	for (i = 1; i < AF_SIZES; i++)
		in.fits[i] = i < 5;	/* (640x400 not on a 640x480 desk with the window's borders; 480x300 does) */
	return in;
}

static int is(const AF_IN *in, int s, int f)
{
	int gs, gf;
	long c;
	af_step(in, &gs, &gf, &c);
	if (gs != s || gf != f)
		printf("  stepped to %dx%d at %s, not %dx%d at %s\n", af_w[gs], af_h[gs], af_fps_words[gf], af_w[s], af_h[s],
		       af_fps_words[f]);
	return gs == s && gf == f;
}

int main(void)
{
	AF_IN in;
	int s, f, k, over;
	long c;
	in = base(1, 3, 900, 500);
	check(is(&in, 1, 4), "160x96 at 12.5, 9 %: up to the cheaper step, 25 a second");
	in = base(2, 3, 4500, 2000);
	check(is(&in, 3, 3), "240x144 at 12.5, 45 % (20 the picture's): up to 320x200 at 12.5 (62 %)");
	in = base(3, 3, 7000, 3500);
	check(is(&in, 3, 3), "320x200 at 12.5, 70 % (35 the picture's): 25 would be 105 %, 640x400 not on the screen: stays");
	in = base(3, 3, 6000, 3000);
	check(is(&in, 3, 4), "320x200 at 12.5, 60 % (30 the picture's): up to 25 at 90 %, the processor used to the full");
	in = base(3, 4, 9200, 6000);
	check(is(&in, 3, 4) && !af_step(&in, &s, &f, &c), "92 % busy, the frames in time and the sound whole: not too much, stays");
	in = base(2, 4, 5000, 2000);
	in.underruns = 2;
	over = af_step(&in, &s, &f, &c);
	check(over && s == 2 && f == 3 && c == af_cost(2, 4), "the sound short at 240x144, 25: down to 12.5, 25 the ceiling");
	in = base(2, 3, 3000, 1000);
	in.ceiling = af_cost(2, 4);
	check(is(&in, 3, 3), "under the ceiling of 240x144 at 25: up by size, not back to 25");
	in = base(3, 3, 5000, 2000);
	in.shown = 50;		/* (the stream slower than it plays) */
	check(is(&in, 3, 2), "two thirds of the frames shown at 320x200, 12.5: down to 10, the smaller cut");
	in = base(1, 3, 900, 500);
	in.fixed_fps = 3;
	check(is(&in, 2, 3), "the rate held at 12.5 by Settings: up by size alone");
	in = base(2, 3, 900, 500);
	in.fixed_size = 2;
	check(is(&in, 2, 4), "the size held at 240x144 by Settings: up by rate alone");
	in = base(1, 1, 9900, 9000);
	check(is(&in, 1, 1), "too much at the least: stays at the least");
	in = base(3, 4, 3000, 1000);
	check(is(&in, 4, 4), "320x200 at 25, room left: up to 480x300 (decided 10 Dec 2026), the step between");
	in = base(4, 4, 3000, 1000);
	check(is(&in, 4, 4), "480x300 at 25, room left but nothing above it on this screen: stays");
	in = base(4, 3, 9000, 6000);
	in.late = 20;
	check(is(&in, 4, 2), "480x300 at 12.5, frames late: down to 10 a second, the smaller cut");
	/* the network counted (0.14): a stream of 63 KB/s at 480x300, 12.5, a link that brought 101 at
	   its fastest: 25 a second (126) more than four fifths of it: stays; the processor alone would
	   climb (a FireBee's case) */
	in = base(4, 3, 1500, 1100);
	check(is(&in, 4, 4), "480x300 at 12.5, the processor 15 %, the network not known: up to 25");
	in.kbs = 63, in.link = 101;
	check(is(&in, 4, 3), "... with the stream 63 KB/s and the link's fastest 101: stays at 12.5");
	in.link = 200;
	check(is(&in, 4, 4), "... the link's fastest 200: up to 25 (126 within 160)");
	/* the owner's Falcon with its DFB1X: 320x200 at 25 played at 60 % (7 Dec 2026); a climb from
	   160x96 at 12.5, its processor as measured scaled, ends there in four steps or fewer */
	s = 1, f = 3;
	for (k = 0; k < 6; k++) {
		long cost = af_cost(s, f), var = 4400L * cost / af_cost(3, 4);	/* (the picture's 44 % at the top) */
		int ns, nf;
		in = base(s, f, 1600 + var, var);
		af_step(&in, &ns, &nf, &c);
		if (ns == s && nf == f)
			break;
		s = ns, f = nf;
	}
	check(s == 3 && f == 4 && k <= 4, "the fast Falcon climbs to 320x200 at 25");
	printf("autofit: %s, %d of %d checks\n", fails ? "FAILED" : "all passed", checks - fails, checks);
	return fails ? 1 : 0;
}
