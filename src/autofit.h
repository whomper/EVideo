/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * autofit.h - Auto's choice of the picture's size and rate (decided 7 Dec
 * 2026, docs/DESIGN.md 5): from what one size and rate were measured to
 * take, the largest that fits. Each is costed by its pixels times its
 * frames: the processor's part that grows with the picture (the frames
 * drawn, the stream's reads and its taking into memory) scaled to it, the
 * rest (the sound fed, the strip, the clock's line) as it is. It fits with
 * the processor at AF_CPU % or under and its stream within four fifths of
 * the most the network was seen to bring. Too much now (a tenth of the
 * frames late or not shown, the sound short even once, or the processor
 * over 85 %): the largest smaller one.
 * Plain C, no TOS: player.c measures, tests/host/test_autofit.c checks.
 */
#ifndef AUTOFIT_H
#define AUTOFIT_H

#define AF_CPU 70			/* % (decided 7 Dec 2026) */

typedef struct {
	int size, fps;			/* measured at: SIZE's and FPS's numbers, 1 to 4 */
	long cpu, var;			/* the processor busy, and its part that grows: hundredths of a % */
	long bps;			/* the stream's bytes for a second of video (0: not known) */
	long link;			/* the most bytes a second the network brought (0: not known) */
	long shown, late;		/* frames shown, and of them late */
	long due;			/* frames the measured time should have shown (0: not known) */
	long underruns;			/* times the sound ran short meanwhile */
	int fixed_size, fixed_fps;	/* Settings' own (0: Auto) */
	int fits[5];			/* fits[s]: size s fits on the screen */
} AF_IN;

/* the size and rate to play at, into *size and *fps */
void af_choose(const AF_IN *in, int *size, int *fps);
/* a size and a rate's cost: pixels times frames, in units that fit a long */
long af_cost(int size, int fps);
extern const short af_w[5], af_h[5];
extern const char *const af_fps_words[5];

#endif
