/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * strip.h - the strip of controls under the picture (decided 6 Dec 2026):
 * EPlay's controls (common's transport.c): Previous, 10 s back, Play/Pause,
 * 10 s forward, Next, the position with its times, the volume.
 */
#ifndef STRIP_H
#define STRIP_H
#include "ui.h"

#define STRIP_PLAY 1
#define STRIP_TIME 2
#define STRIP_NAV 4
#define STRIP_VOL 8
#define STRIP_ALL 0xff

void strip_init(void);
void strip_exit(void);				/* the screen's pens back */
short strip_height(void);
short strip_min_width(void);
void strip_layout(const GRECT *r);
void strip_draw(const GRECT *clip, int parts);	/* inside the window's rectangle pass */
void strip_update(int parts);			/* drawn again through the window's rectangles */
void strip_click(short x, short y);
#endif
