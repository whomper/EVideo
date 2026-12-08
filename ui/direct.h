/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * direct.h - Direct (DESIGN.md 1, decided 5 Dec 2026): an MP4 decoded on
 * this Atari by VDEC.OVL (common/vdecovl), from its disk or a plain HTTP
 * address read in parts. The overlay is loaded when a Direct video opens
 * and let go when it closes; what plays it is player.c's.
 */
#ifndef DIRECT_H
#define DIRECT_H

#include "vdec.h"

/* 1: this Atari decodes (a 68040, 68060 or 68080 with its FPU, or the
   FireBee's ColdFire) and VDEC.OVL is beside the program; why not in
   *why otherwise (for the log) */
int dv_capable(const char **why);
/* 1: an address Direct plays: http:// or https:// (TLS.OVL) to a file
   named .mp4, .m4v or .mov */
int dv_url(const char *url);
/* 1: a file Direct plays, by its name */
int dv_file(const char *path);

/* the video opened (path a file's, or an http:// or https:// address): the overlay
   loaded, the source opened, its index read; with VDEC_SOUND in want, a
   second decoder for its sound alone (info says it). 0 with err said */
int dv_open(const char *src, int want, VDEC_INFO *info, char *err, int errlen);
int dv_next(VDEC_OUT *o, char *err, int errlen);	/* vdec_next's: the pictures */
int dv_next_sound(VDEC_OUT *o, char *err, int errlen);	/* the sound, decoded apart (0: none, or its end) */
int dv_seek(long ms);
void dv_close(void);		/* the source closed, the overlay let go */
int dv_is_open(void);
const char *dv_version(void);	/* the overlay's ("1.00 (FFmpeg 7.1)"), "" when none */

#endif
