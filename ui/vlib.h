/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vlib.h - File > Library...: the family's library window (common's
 * libwin.c and libgem.c, Jellyfin through libjf.c) for EVideo's videos
 * (decided 6 Dec 2026, AERA-Atari standards/LIBRARY.md): a video chosen
 * there plays through the Gateway's video service by its id and the
 * account's key (videogate's jf=), from where it was stopped, and where
 * it is stopped is told back to Jellyfin.
 */
#ifndef VLIB_H
#define VLIB_H
#include "ui.h"
#include "medialib.h"

void lib_init(void);			/* once, at the start (after prefs_read) */
void lib_open(void);			/* File > Library... */
int lib_message(short *msg);		/* 1 when the message was its window's */
int lib_key(const AEVENT *ev);
int lib_button(const AEVENT *ev, void (*idle)(void), void (*msg)(short *m));
void lib_step(void);
int lib_is_open(void);			/* its window open: it wants turns (its rows, its pictures) */
void lib_quitting(void);
void lib_palette(void);			/* the pens changed: the rows' pictures made again */
/* a line of the library's ("jellyfin:<id>"): its id into id (ML_ID); 0 if it isn't one */
int lib_line(const char *line, char *id);
const char *lib_key_of(void);		/* the account's key ("" signed out) */
/* where a library video stopped (at_ms) or that it ended, told to Jellyfin */
void lib_report(const char *line, unsigned long at_ms, int ended);
/* Settings' Sign in: 1 signed in, else 0 with why */
int lib_signin(int platform, ML_ACCOUNT *a, const char *password, char *why, int wn);

#endif
