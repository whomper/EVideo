/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * strip.c - the strip of controls under the picture (strip.h): EPlay's own
 * controls, through common's transport.c (decided 6 Dec 2026, so that the
 * user feels at home): Previous, 10 s back, Play/Pause, 10 s forward and
 * Next in the middle, the position under them with the times either side,
 * the speaker and the volume on the right, at EPlay's bar's height. In
 * EPlay's colours on 256 colours (none of the video's pens 192-255) and
 * true colour; black and white on 16 and 4 colours, where the video holds
 * the pens (its palette keeps pen 0 white and pen 1 black), and in mono.
 * Only what changed is drawn again: the times each second, Play/Pause as
 * it changes, a button as it is pressed.
 */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "click.h"
#include "strip.h"
#include "prefs.h"
#include "snd.h"
#include "vsound.h"
#include "player.h"
#include "transport.h"

#define POOL_WORDS 256		/* the masks: about 100 words on VGA */

static GRECT all;
static int held = TP_NONE;
static long drag_ms = -1;		/* the position bar held: where it is (EPlay's drag), else -1 */
static unsigned short pool_fallback[POOL_WORDS];

short strip_height(void)
{
	return (short)(4 * ch + 4);	/* (EPlay's bar in the system font) */
}

short strip_min_width(void)
{
	return (short)(40 * cw);
}

#ifndef TPC_SYS
#define TPC_SYS 0	/* (common before its TPC_SYS: the strip's pens searched as before) */
#endif

void strip_init(void)
{
	/* the masks are blitted: ST RAM */
	unsigned short *p = Mxalloc((long)POOL_WORDS * 2, 0);
	if ((long)p <= 0)
		p = pool_fallback;
	tp_init(p, POOL_WORDS, 0);
	/* (TPC_SYS: the Gateway's f8 holds every register but GEM's 16 while on top) */
	tp_colours((planes <= 4 ? TPC_MONO : 0) | TPC_PIC | (player_full8() ? TPC_SYS : 0));
}

void strip_exit(void)
{
	tp_colours_back();
}

void strip_layout(const GRECT *r)
{
	/* the volume on the right in EPlay's 7 columns; as much again on the
	   left, so that the buttons are in the middle of the window */
	short side = (short)(6 + 7 * cw + 8);
	GRECT ctl, vol;
	all = *r;
	vol.x = (short)(r->x + r->w - 6 - 7 * cw);
	vol.y = r->y + 1;
	vol.w = (short)(7 * cw);
	vol.h = (short)(r->h - 1);
	ctl.x = (short)(r->x + side);
	ctl.y = r->y + 1;
	ctl.w = (short)(r->w - 2 * side);
	ctl.h = (short)(r->h - 1);
	tp_layout(&ctl, &vol);
}

static void state(TP_STATE *s)
{
	int ps = player_state();
	memset(s, 0, sizeof(*s));
	s->loaded = ps >= PS_WAITING;
	s->playing = ps == PS_PLAYING;
	/* (a jump connecting: its position and the length known, not 0:00) */
	s->len_ms = s->loaded || (ps == PS_CONNECTING && player_len_ms()) ? (long)player_len_ms() : 0;
	s->at_ms = s->loaded || s->len_ms ? (long)player_pos_ms() : 0;
	if (drag_ms >= 0)
		s->at_ms = drag_ms;	/* (held: the bar and the time where the pointer is) */
	s->live = s->loaded && !s->len_ms;	/* (no length: a stream) */
	s->can_skip = s->loaded && s->len_ms > 0;
	s->held = held;
	/* the volume where there is sound to play (common's steps, snd.h) */
	s->vol_max = vs_machine() && prefs_sound() ? SND_VOL_MAX : 0;
	s->vol = s->vol_max ? prefs_volume() : 0;
}

void strip_draw(const GRECT *clip, int parts)
{
	GRECT c = *clip;
	TP_STATE s;
	short pxy[4];
	if (!rc_intersect(&all, &c))
		return;
	pxy[0] = c.x;
	pxy[1] = c.y;
	pxy[2] = c.x + c.w - 1;
	pxy[3] = c.y + c.h - 1;
	vs_clip(vdi_h, 1, pxy);		/* (tp_box and tp_line aren't cut by hand) */
	state(&s);
	tp_begin(&c);
	if (parts == STRIP_ALL) {
		tp_box(all.x, all.y, all.w, all.h, tp_pen[TP_BAR], 0);
		tp_box(all.x, all.y, all.w, 1, 1, 0);	/* (black under the picture, as EPlay's bar's foot) */
		tp_draw(TPP_ALL, &s);
	} else
		tp_draw((parts & STRIP_PLAY ? TPP_PLAY : 0) | (parts & STRIP_TIME ? TPP_TIME : 0) |
			(parts & STRIP_NAV ? TPP_NAV : 0) | (parts & STRIP_VOL ? TPP_VOL : 0), &s);
	tp_end();
	vs_clip(vdi_h, 0, pxy);
	draw_forget();			/* (the VDI's attributes as transport.c left them) */
}

static void area(int parts, GRECT *a)
{
	if (parts == STRIP_PLAY)
		tp_area(TP_PLAY, a);
	else if (parts == STRIP_TIME)
		tp_area(-TPP_TIME, a);
	else if (parts == STRIP_NAV)
		tp_area(-TPP_NAV, a);
	else if (parts == STRIP_VOL)
		tp_area(-TPP_VOL, a);
	else
		*a = all;
}

void strip_update(int parts)
{
	short wh = main_window();
	GRECT r, a;
	int took;
	if (wh <= 0)
		return;
	area(parts, &a);
	took = press_update_begin();	/* (a press tracked meanwhile: click.h) */
	graf_mouse(M_OFF, 0);
	wind_get(wh, WF_FIRSTXYWH, &r.x, &r.y, &r.w, &r.h);
	while (r.w && r.h) {
		GRECT c = r;
		if (rc_intersect(&a, &c))
			strip_draw(&c, parts);
		wind_get(wh, WF_NEXTXYWH, &r.x, &r.y, &r.w, &r.h);
	}
	graf_mouse(M_ON, 0);
	press_update_end(took);
}

/* the button held down over a control: drawn pressed while the pointer is
   on it, the video going on meanwhile; 1 when let go over it (selected on
   press, done on release: guidelines 5.8) */
static int track(int hit, short *x, short *y)
{
	short b = 1, k;
	int part = hit == TP_PLAY ? STRIP_PLAY : STRIP_NAV, on = 1;
	held = hit;
	strip_update(part);
	for (;;) {
		graf_mkstate(x, y, &b, &k);
		if (!(b & 1))
			break;
		if ((tp_hit(*x, *y) == hit) != on) {
			on = !on;
			held = on ? hit : TP_NONE;
			strip_update(part);
		}
		player_step();
		evnt_timer_(20);
	}
	held = TP_NONE;
	if (on)
		strip_update(part);
	return tp_hit(*x, *y) == hit;
}

void strip_click(short x, short y)
{
	int hit = tp_hit(x, y);
	switch (hit) {
	case TP_PLAY:
		if (player_state() >= PS_WAITING && track(hit, &x, &y))
			player_pause();
		break;
	case TP_BACK:
	case TP_FWD:
		if (player_len_ms() && track(hit, &x, &y))
			player_skip(hit == TP_BACK ? -10 : 10);
		break;
	case TP_POS:
		/* held: the bar and the time follow the pointer, the video plays
		   on meanwhile; let go, it goes there (EPlay's drag, decided 7 Dec
		   2026) */
		if (player_len_ms()) {
			short b = 1, k, lastx = -1;
			long len = (long)player_len_ms();
			while (b & 1) {
				if (x != lastx) {
					int at = tp_pos_at(x);
					lastx = x;
					drag_ms = len / 1000 * at + len % 1000 * at / 1000;
					strip_update(STRIP_TIME);
				}
				graf_mkstate(&x, &y, &b, &k);
				if (b & 1) {
					player_step();
					evnt_timer_(20);
				}
			}
			{
				long to = drag_ms;
				drag_ms = -1;
				player_seek((unsigned long)to);
				strip_update(STRIP_TIME);
			}
		}
		break;
	case TP_VOL:
		/* the volume where it is let go, heard as it moves (as EPlay's) */
		if (vs_machine() && prefs_sound()) {
			short b = 1, k;
			int last = -1;
			while (b & 1) {
				int v = tp_vol_at(x, SND_VOL_MAX);
				if (v != last) {
					last = v;
					prefs_set_volume(v);
					vs_volume(v);
					strip_update(STRIP_VOL);
					{
						char l[40];
						snprintf(l, sizeof(l), "EVIDEO volume %d\n", v);
						nf_debug(l);	/* (the rigs') */
					}
				}
				graf_mkstate(&x, &y, &b, &k);
				if (b & 1) {
					player_step();
					evnt_timer_(20);
				}
			}
		}
		break;
	default:			/* (Previous and Next: no list yet) */
		break;
	}
}
