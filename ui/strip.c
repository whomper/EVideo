/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * strip.c - the slim strip under the picture (strip.h): drawn in the
 * system font and pens 0 and 1, so it reads the same in mono and in
 * colour (guidelines 5.2: never by colour alone); the position bar's
 * played part filled, the rest a line. Only what changed is drawn again:
 * the times and the bar each second, the button when it changes.
 */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "strip.h"
#include "player.h"

static GRECT all, b_play, b_back, b_on, w_t0, w_bar, w_t1, w_vol;

short strip_height(void)
{
	return (short)(ch + 8);
}

short strip_min_width(void)
{
	return (short)(40 * cw);
}

void strip_init(void)
{
}

static void rect(GRECT *r, short x, short y, short w, short h)
{
	r->x = x, r->y = y, r->w = w, r->h = h;
}

void strip_layout(const GRECT *r)
{
	short x = r->x + 4, y = r->y + 4, bw = (short)(3 * cw + 4);
	all = *r;
	rect(&b_play, x, y, (short)(2 * cw + 4), ch);
	x += b_play.w + 6;
	rect(&b_back, x, y, bw, ch);
	x += bw + 2;
	rect(&b_on, x, y, bw, ch);
	x += bw + 10;
	rect(&w_t0, x, y, (short)(5 * cw), ch);
	rect(&w_vol, (short)(r->x + r->w - 4 - 6 * cw), y, (short)(6 * cw), ch);
	rect(&w_t1, (short)(w_vol.x - 10 - 5 * cw), y, (short)(5 * cw), ch);
	rect(&w_bar, (short)(w_t0.x + w_t0.w + 6), y, (short)(w_t1.x - 6 - (w_t0.x + w_t0.w + 6)), ch);
}

static void fmt(char *s, int n, unsigned long ms)
{
	unsigned long t = ms / 1000;
	if (t >= 3600)
		snprintf(s, (size_t)n, "%lu:%02lu:%02lu", t / 3600, t / 60 % 60, t % 60);
	else
		snprintf(s, (size_t)n, "%lu:%02lu", t / 60, t % 60);
}

static void button(const GRECT *b, const char *label, int on)
{
	GRECT r = *b;
	fill(&r, 0);
	frame(&r, 1);
	text_at((short)(r.x + (r.w - (short)strlen(label) * cw) / 2), r.y, label, (long)strlen(label), 8, on ? 0 : TX_DIM);
}

static void draw_play(void)
{
	GRECT r = b_play;
	short cx = r.x + r.w / 2, cy = r.y + r.h / 2, h = (short)(r.h / 2 - 2);
	int can = player_state() >= PS_WAITING;
	fill(&r, 0);
	frame(&r, 1);
	if (player_state() == PS_PLAYING) {
		GRECT a, b;
		rect(&a, (short)(cx - 4), (short)(cy - h), 3, (short)(2 * h + 1));
		rect(&b, (short)(cx + 2), (short)(cy - h), 3, (short)(2 * h + 1));
		fill(&a, 1);
		fill(&b, 1);
	} else {
		short k;
		for (k = 0; k <= h; k++)	/* a triangle, a line a row */
			line_col((short)(cx - h / 2), (short)(cy - h + k), (short)(cx - h / 2 + k), (short)(cy - h + k), can ? 1 : 1),
			line_col((short)(cx - h / 2), (short)(cy + h - k), (short)(cx - h / 2 + k), (short)(cy + h - k), 1);
	}
}

static void draw_time(void)
{
	char a[12], b[12];
	unsigned long at = player_pos_ms(), len = player_len_ms();
	GRECT r;
	fill(&w_t0, 0);
	fill(&w_t1, 0);
	fill(&w_bar, 0);
	if (player_state() < PS_WAITING)
		return;
	fmt(a, sizeof(a), at);
	text_at((short)(w_t0.x + w_t0.w - (short)strlen(a) * cw), w_t0.y, a, (long)strlen(a), 8, 0);
	if (len) {
		fmt(b, sizeof(b), len);
		text_at(w_t1.x, w_t1.y, b, (long)strlen(b), 8, 0);
	}
	hline(w_bar.x, (short)(w_bar.x + w_bar.w - 1), (short)(w_bar.y + w_bar.h / 2));
	if (len) {
		long f = (long)((at > len ? len : at) / 100) * w_bar.w / (long)(len / 100 ? len / 100 : 1);
		rect(&r, w_bar.x, (short)(w_bar.y + w_bar.h / 2 - 2), (short)f, 5);
		fill(&r, 1);
	}
}

static void draw_vol(void)
{
	/* the volume: the sound comes with 0.3; drawn dim until then */
	GRECT r = w_vol;
	fill(&r, 0);
	text_at(r.x, r.y, "Vol", 3, 3, TX_DIM);
	rect(&r, (short)(w_vol.x + 4 * cw), (short)(w_vol.y + w_vol.h / 2), (short)(2 * cw), 1);
	line_col(r.x, r.y, (short)(r.x + r.w - 1), r.y, 1);
}

void strip_draw(const GRECT *clip, int parts)
{
	GRECT c = *clip;
	if (!rc_intersect(&all, &c))
		return;
	if (parts == STRIP_ALL) {
		GRECT g = all;
		fill(&g, 0);
		hline(all.x, (short)(all.x + all.w - 1), all.y);
		button(&b_back, "\x04" "10", player_state() >= PS_WAITING);
		button(&b_on, "10\x03", player_state() >= PS_WAITING);
		draw_vol();
	}
	if (parts & STRIP_PLAY)
		draw_play();
	if (parts & STRIP_TIME)
		draw_time();
}

void strip_update(int parts)
{
	short wh = main_window();
	GRECT r, a = parts == STRIP_PLAY ? b_play : parts == STRIP_TIME ? all : all;
	if (wh <= 0)
		return;
	wind_update(BEG_UPDATE);
	graf_mouse(M_OFF, 0);
	wind_get(wh, WF_FIRSTXYWH, &r.x, &r.y, &r.w, &r.h);
	while (r.w && r.h) {
		GRECT c = r;
		if (rc_intersect(&a, &c)) {
			draw_forget();
			clip_on(&c);
			strip_draw(&c, parts);
			clip_off();
		}
		wind_get(wh, WF_NEXTXYWH, &r.x, &r.y, &r.w, &r.h);
	}
	graf_mouse(M_ON, 0);
	wind_update(END_UPDATE);
}

static int in(const GRECT *b, short x, short y)
{
	return x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h;
}

/* the button let go: where the pointer is then (selected on press, done on release: guidelines 5.8) */
static void release(short *x, short *y)
{
	short b = 1, k;
	while (b & 1) {
		graf_mkstate(x, y, &b, &k);
		if (b & 1)
			evnt_timer_(20);
	}
}

void strip_click(short x, short y)
{
	const GRECT *hit = in(&b_play, x, y) ? &b_play : in(&b_back, x, y) ? &b_back : in(&b_on, x, y) ? &b_on :
			   in(&w_bar, x, y) ? &w_bar : 0;
	if (!hit)
		return;
	release(&x, &y);
	if (!in(hit, x, y))
		return;			/* (let go elsewhere: nothing) */
	if (hit == &b_play)
		player_pause();
	else if (hit == &b_back)
		player_skip(-10);
	else if (hit == &b_on)
		player_skip(10);
	else if (player_len_ms()) {
		unsigned long len = player_len_ms();
		player_seek((unsigned long)((long)(x - w_bar.x) * (long)(len / 100) / (w_bar.w ? w_bar.w : 1)) * 100);
	}
}
