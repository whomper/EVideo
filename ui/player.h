/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * player.h - playing a video through the Gateway (docs/DESIGN.md 3, 4):
 * the connection, the stream read into a ring, each frame checked and put
 * on the screen at its time.
 */
#ifndef PLAYER_H
#define PLAYER_H
#include "ui.h"
#include "avs.h"

enum { PS_IDLE, PS_CONNECTING, PS_WAITING, PS_PLAYING, PS_PAUSED, PS_ENDED };

void player_init(void);
void player_exit(void);
void player_pixel(short w_um, short h_um);	/* the screen's pixel (the VDI's micrometres) */
void player_size(short *w, short *h);		/* the picture's area in the window */
void player_layout(const GRECT *pic);
void player_draw(const GRECT *clip);		/* inside the window's rectangle pass */
void player_open_dialog(void);
int player_open_file(const char *path);		/* File > Open...: a video saved by EVideo */
int player_can_save(void);			/* the whole video in memory */
int player_save(const char *path);
void player_play(const char *url, unsigned long at_ms);
void player_pause(void);
void player_stop(void);
void player_skip(int seconds);
void player_seek(unsigned long ms);
void player_topped(int on);
unsigned long player_wait(void);		/* how long the next event wait may last, ms */
void player_step(void);				/* the network, the frames due: once a turn */
int player_state(void);
unsigned long player_pos_ms(void);
unsigned long player_len_ms(void);
const char *player_title(void);

/* main.c */
short main_window(void);
int main_whole(const GRECT *pic);
void main_redraw(const GRECT *area);
void main_resize(void);
void main_title(const char *t);

#endif
