/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * prefs.h - EVideo's settings: evideo.inf beside the program (a program
 * only: guidelines 6.1), and the Settings dialog (common's settings.c).
 */
#ifndef PREFS_H
#define PREFS_H

#include "urlhist.h"

/* Picture, as Settings names them (decided 6 Dec 2026) */
/* (in their order here; the INF keeps 640x400 its 4 and 480x300 5, decided 10 Dec 2026: prefs.c's inf_size) */
enum { SIZE_AUTO, SIZE_160, SIZE_240, SIZE_320, SIZE_480, SIZE_640 };
enum { COL_SCREEN, COL_GREY, COL_BW };
enum { FPS_AUTO, FPS_625, FPS_10, FPS_125, FPS_25 };

void prefs_read(void);		/* evideo.inf, once, at the start (NATFEATS= too) */
void prefs_flush(void);		/* written back if anything changed: at quit */
void prefs_dialog(void);	/* Options > Settings... */

int prefs_size(void);
int prefs_colours(void);
int prefs_fps(void);
int prefs_own_colours(void);	/* the video's own colours on 16 and 4 (D2) */
const char *prefs_gate(void);	/* the Gateway's address, "" none */
unsigned short prefs_port(void);
const char *prefs_last(void);	/* the last address played */
void prefs_set_last(const char *url);	/* and to the front of the last addresses */
const URLHIST *prefs_recent(void);	/* the last addresses opened, the newest first */
int prefs_log(void);
int prefs_sysfsel(void);
int prefs_sound(void);		/* Settings' Sound: on */
int prefs_sound_auto(void);
extern int nf_log;		/* NFLOG=1 (a rig's, with NATFEATS=1): the log's lines on the emulator's console */	/* SOUNDAUTO=1: the sound's quality lowered when the network is short */
int prefs_tiles(void);		/* CODEBOOK=2: Frames, Tiles: the tiles' frames where the Gateway says they serve */
int prefs_codebook(void);	/* CODEBOOK=1 or 2: the codebook's frames (Settings' Frames: Codebook, Tiles) */
int prefs_udp(void);		/* UDP=0 in the INF: TCP always (docs/UDP.md 10) */
int prefs_direct(void);		/* Settings' Play through: Direct (an MP4's address decoded here) */
int prefs_quality(void);	/* its Quality (vsound.h's VQ_*) */
int prefs_volume(void);		/* the strip's volume, 0 to SND_VOL_MAX (snd.h) */
void prefs_set_volume(int v);
/* what Auto measured fits (SIZE's and FPS's numbers, 1 to 4), 0 0 before it has */
void prefs_auto(int *size, int *fps);
void prefs_set_auto(int size, int fps);
/* the library (vlib.c): its platform when signed in (0 none, 1 Jellyfin),
   the account (written back with prefs_lib_saved), the window's place */
#include "medialib.h"
int prefs_lib_platform(void);
ML_ACCOUNT *prefs_lib_account(void);
void prefs_lib_saved(void);
int prefs_libwindow(short *x, short *y, short *w, short *h);
int prefs_libwindow_open(void);
void prefs_set_libwindow(short x, short y, short w, short h, int open);	/* "Use the system file selector" (guidelines 5.12) */
const char *prefs_folder(void);	/* the folder last opened from or saved to ("" none) */
void prefs_set_folder(const char *dir);
void prefs_set_log(int on);
int prefs_window(short *x, short *y);	/* 1 when a place is kept */
void prefs_set_window(short x, short y);
int prefs_loadwindow(short *x, short *y);	/* the Performance window's place: 1 when kept */
int prefs_loadwindow_open(void);	/* open at the end before */
int prefs_loadwindow_line(void);	/* its small view */
void prefs_set_loadwindow(short x, short y, int open);
void prefs_set_loadwindow_line(int on);

#endif
