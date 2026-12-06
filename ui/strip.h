/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * strip.h - the slim strip of controls under the picture (decided 6 Dec
 * 2026): one row of Play/Pause, 10 s back and on, the position bar with
 * its times, the volume.
 */
#ifndef STRIP_H
#define STRIP_H
#include "ui.h"

#define STRIP_PLAY 1
#define STRIP_TIME 2
#define STRIP_ALL 0xff

void strip_init(void);
short strip_height(void);
short strip_min_width(void);
void strip_layout(const GRECT *r);
void strip_draw(const GRECT *clip, int parts);	/* inside the window's rectangle pass */
void strip_update(int parts);			/* drawn again through the window's rectangles */
void strip_click(short x, short y);
#endif
