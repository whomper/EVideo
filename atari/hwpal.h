/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * hwpal.h - the screen's 256 colour registers by the hardware's own index,
 * not the VDI's pens (whose order differs, and which NVDI keeps in a table
 * of its own): the Falcon's VgetRGB and VsetRGB (XBIOS 94 and 93), the
 * TT's EgetPalette and EsetPalette (XBIOS 85 and 84, 12 bits). Colours as
 * 0x00RRGGBB. EVideo's full 256-colour picture (f8, decided 10 Dec 2026):
 * read once, set while its window is on top, put back exactly after.
 */
#ifndef HWPAL_H
#define HWPAL_H

/* 1 a Falcon's video, 2 a TT's, 0 neither (a graphics card: the VDI's) */
int hwpal_kind(void);
/* n registers from first into rgb (0x00RRGGBB): 1, or 0 where none */
int hwpal_get(int first, int n, long *rgb);
int hwpal_set(int first, int n, const long *rgb);

#endif
