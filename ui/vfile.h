/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vfile.h - File > Open... and File > Save as...: EVideo's own files
 * (.evd), through the family's file dialog.
 */
#ifndef VFILE_H
#define VFILE_H

void vfile_open(void);
void vfile_save(void);		/* greyed until the whole video is in memory */

#endif
