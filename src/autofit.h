/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * autofit.h - Auto's next step in the picture's size and rate (decided 7
 * Dec 2026, docs/DESIGN.md 5): from what the size and rate playing now
 * were measured to take, one step. Up: one size larger or one rate higher,
 * the cheaper of the two that fits; it fits with the processor at AF_CPU %
 * or under (95: the processor used to the full, decided 10 Dec 2026; 70
 * before), its part that grows with the picture (the frames drawn, the
 * stream taken into memory) scaled by the pixels times the frames, the rest
 * (the network's calls, the sound fed, the strip) as it is. Down, at once,
 * when this is too much (a tenth of the frames late or not shown, or the
 * sound short even once; the processor busy alone is not, decided 10 Dec
 * 2026: it was over 85 % before): one size smaller or one
 * rate lower, the smaller cut. Never back up to a step that was too much
 * in this video (the ceiling). Plain C, no TOS: player.c measures and
 * changes the stream without a gap, tests/host/test_autofit.c checks.
 */
#ifndef AUTOFIT_H
#define AUTOFIT_H

#define AF_SIZES 6		/* 0 Auto, 160x96, 240x144, 320x200, 480x300 (decided 10 Dec 2026), 640x400 */
#define AF_CPU 95			/* % (decided 10 Dec 2026: the processor used to the full) */

typedef struct {
	int size, fps;			/* playing at: the size 1 to 5, the rate 1 to 4 */
	long cpu, var;			/* the processor busy, and its part that grows: hundredths of a % */
	long shown, late;		/* frames shown, and of them late */
	long due;			/* frames the measured time should have shown (0: not known) */
	long underruns;			/* times the sound ran short meanwhile */
	int fixed_size, fixed_fps;	/* Settings' own (0: Auto) */
	int fits[AF_SIZES];		/* fits[s]: size s fits on the screen */
	long ceiling;			/* a cost too much in this video (0: none yet) */
	long kbs, link;			/* the stream's KB a second at this step, and the fastest the network
					   brought (0: not known); a step up only within four fifths of it (0.14:
					   a FireBee's Auto went to 25 a second on a link that brought a third) */
} AF_IN;

/* the next size and rate into *size and *fps (the same: stay); 1 when it
   was too much (a step down, or none possible), and *ceiling set */
int af_step(const AF_IN *in, int *size, int *fps, long *ceiling);
/* a size and a rate's cost: pixels times frames, in units that fit a long */
long af_cost(int size, int fps);
extern const short af_w[AF_SIZES], af_h[AF_SIZES];
extern const char *const af_fps_words[5];

#endif
