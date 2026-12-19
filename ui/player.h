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
int player_quiet(void);		/* the Performance window's turn: nothing plays, or a frame just shown */
void player_step(void);				/* the network, the frames due: once a turn */
void player_feed(void);				/* the sound alone, from memory (the library's waits) */
int player_state(void);
unsigned long player_pos_ms(void);
unsigned long player_len_ms(void);
const char *player_title(void);

/* the Performance window's figures (perfwin.c), over the time since the
   last call: on 0 when nothing plays (the rest none), 2 paused */
typedef struct {
	int on;
	int cpu;			/* EVideo's turns' share of the time, % (-1 none yet) */
	long shown10;			/* frames shown a second, x 10 (-1 none: paused) */
	long late;			/* of them shown late */
	int fps100;			/* the video's frames a second, x 100 */
	long ready_ms, ready_most;	/* come ahead of the place played (-1 none); its scale's most */
	long kept_ms, kept_bytes, budget;	/* the time kept to jump in (-1 none), its memory, the most */
	long len_ms;			/* the video's length (0 unknown) */
	short w, h;			/* the picture */
	int colours;			/* 2, 4, 16, 64; 0 true colour */
	long rate;			/* bytes come a second */
	long rate_most;			/* the most a second this stream (0 none yet) */
	long read_gap;			/* the longest time between two reads of the network, ms (-1 none):
					   STinG takes its window (5840 bytes) and waits for a read, so
					   the network gives at most the window each gap */
	int file, whole;		/* from a file; all of it come */
	int udp;			/* the stream: 0 by TCP, 1 by UDP, 2 by UDP fallen back to TCP */
} PLOAD;
void player_load(PLOAD *l);
int player_full8(void);		/* f8: the registers past GEM's 16 pens the picture's while on top */
void player_load_watch(int on);

/* main.c */
short main_window(void);
int ours_on_top(void);		/* one of EVideo's windows on top (main.c) */
int main_whole(const GRECT *pic);
void main_redraw(const GRECT *area);
void main_resize(void);
void main_title(const char *t);

/* where the time went (the 10 s log line, decided 13 Dec 2026: an owner's
   log to say it): TM_GEM the event call (its wait too), TM_READ the network's
   reads, TM_FRAMES the frames taken and shown, TM_SOUND the sound fed,
   TM_WINDOWS the Performance and library windows' turns; tm_turn_max the
   longest pass of the main loop */
enum { TM_GEM, TM_READ, TM_FRAMES, TM_SOUND, TM_WINDOWS, TM_TAKE, TM_STEP, TM_N };
extern unsigned long tm[TM_N], tm_mx[TM_N + 1], tm_turn_max, tm_evnt_mx;
extern short tm_evnt_which, tm_evnt_msg;
/* a part's time in the 10 s line: the sum and the longest once (TM_N: player_step whole) */
#define TM_ADD(k, d) do { unsigned long d_ = (d); tm[k] += d_; if (d_ > tm_mx[k]) tm_mx[k] = d_; } while (0)

#endif
