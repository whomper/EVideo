/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * perfwin.c - View > Performance (decided 6 Dec 2026, DESIGN.md 4; its
 * mock-up docs/mockups/0.4-performance): EVideo's rows on common's engine
 * (loadwin.h, EPlay's window shared), the figures player.c's (player_load):
 *   the processor   the share of the time EVideo's turns take
 *   Frames          shown a second, green to the video's own; under it
 *                   the video's and how many came late
 *   Video ready     come ahead of the place played (the cyan bar; its
 *                   scale the Gateway's lead, or the rest of a video all here)
 *   Kept            the time kept in memory to jump in, of the video's
 *                   length; the memory it takes (not in the small view)
 *   the footer      the picture's size and colours, the network's rate,
 *                   the most this video, the longest gap between reads
 * The engine gives the rigs "EVIDEO load window ..." and "EVIDEO load
 * height ..."; the look here "EVIDEO load cpu ...".
 */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "tos.h"
#include "loadwin.h"
#include "player.h"
#include "prefs.h"
#include "perfwin.h"

static const char *cpu_name(void)
{
#ifdef __mcoldfire__
	return "ColdFire";
#else
	long c = get_cookie(0x5F435055L);	/* '_CPU' */
	return c >= 60 ? "68060" : c >= 40 ? "68040" : c >= 30 ? "68030" : c >= 20 ? "68020" : "68000";
#endif
}

static LW_ROW rows[4] = {
	{ LW_METER, "68000", 0, 0, 0, 0 },
	{ LW_METER, "Frames", 0, 1, 1, 0 },
	{ LW_BAR, "Video ready", "Ready", 0, 0, 0 },
	{ LW_BAR, "Kept", 0, 0, 0, 1 },
};
static LW_DEF def;
static long ready_cap, ready_seen;
static int looked;
/* a look's figures, drawn in three turns (an 8 MHz ST took 110-160 ms
   for the four rows in one, over the guidelines' 100 for a job's turn):
   the processor, the frames, then the bars and the footer */
static PLOAD l;
static int part = 3;

/* a time as the strip gives it: m:ss */
static void mss(char *s, int n, long ms)
{
	long t = ms / 1000;
	snprintf(s, (size_t)n, "%ld:%02ld", t / 60, t % 60);
}

/* a size: "640 KB", "1.2 MB" */
static void size_of(char *s, int n, long b)
{
	if (b < 1000L * 1024)
		snprintf(s, (size_t)n, "%ld KB", (b + 1023) / 1024);
	else
		snprintf(s, (size_t)n, "%ld.%ld MB", b / 1048576L, b % 1048576L * 10 / 1048576L);
}

static void draw_part(int n)
{
	char a[80], b[40], c[16];
	long most;
	if (n == 0) {
		lw_meter(0, l.cpu, 0, 0);
		return;
	}
	if (n == 2)
		goto bars;
	/* the frames: shown a second, of the video's */
	if (l.shown10 >= 0 && l.fps100 > 0) {
		long pc = l.shown10 * 1000 / l.fps100;
		snprintf(a, sizeof(a), "%ld.%ld/s", l.shown10 / 10, l.shown10 % 10);
		snprintf(b, sizeof(b), "%ld.%ld", l.shown10 / 10, l.shown10 % 10);
		lw_meter(1, (int)(pc > 100 ? 100 : pc), a, b);
	} else
		lw_meter(1, -1, 0, 0);
	if (l.fps100 > 0) {
		int f = l.fps100;
		if (f % 100 == 0)
			snprintf(c, sizeof(c), "%d", f / 100);
		else if (f % 10 == 0)
			snprintf(c, sizeof(c), "%d.%d", f / 100, f % 100 / 10);
		else
			snprintf(c, sizeof(c), "%d.%02d", f / 100, f % 100);
		if (l.shown10 >= 0)
			snprintf(a, sizeof(a), "of %s; %ld late", c, l.late);
		else
			snprintf(a, sizeof(a), "of %s", c);
		lw_sub(1, a);
	} else
		lw_sub(1, "");
	return;
bars:
	/* the video ready: its scale grows with what was seen, to its most */
	if (l.ready_ms >= 0) {
		long ms = l.ready_ms / 100 * 100;
		if (l.ready_most != ready_cap) {
			ready_cap = l.ready_most;
			ready_seen = 0;
		}
		if (l.ready_ms > ready_seen)
			ready_seen = l.ready_ms;
		most = lw_scale_ms(ready_seen, ready_cap);
		if (ms >= 600000L) {
			snprintf(a, sizeof(a), "%ld min", ms / 60000);
			snprintf(b, sizeof(b), "%ldm", ms / 60000);
		} else {
			snprintf(a, sizeof(a), "%2ld.%ld s", ms / 1000, ms % 1000 / 100);
			snprintf(b, sizeof(b), "%ld.%lds", ms / 1000, ms % 1000 / 100);
		}
		if (most >= 60000 && !(most % 60000))
			snprintf(c, sizeof(c), "%ld min", most / 60000);
		else
			snprintf(c, sizeof(c), "%ld s", (most + 500) / 1000);
		lw_bar(2, ms, most, a, b, most > 0 ? c : 0);
	} else {
		ready_cap = -1;
		ready_seen = 0;
		lw_bar(2, -1, 0, 0, 0, 0);
	}
	/* kept: the time of the video's length, the memory it takes */
	if (l.kept_ms >= 0) {
		long len = l.len_ms > l.kept_ms ? l.len_ms : l.kept_ms;
		size_of(a, sizeof(a), l.kept_bytes);
		if (l.len_ms > 0)
			mss(c, sizeof(c), l.len_ms);
		lw_bar(3, l.kept_ms, len > 0 ? len : 1, a, a, l.len_ms > 0 ? c : 0);
	} else
		lw_bar(3, -1, 0, 0, 0, 0);
	/* the footer: the picture, the network's rate */
	if (!l.on)
		snprintf(a, sizeof(a), "Nothing plays.");
	else if (!l.w)
		snprintf(a, sizeof(a), "Connecting...");
	else {
		int n;
		if (l.colours)
			/* (short, so the reads' gap fits: decided 10 Dec 2026) */
			n = snprintf(a, sizeof(a), "%dx%d, %d Col; ", l.w, l.h, l.colours);
		else
			n = snprintf(a, sizeof(a), "%dx%d, true colour; ", l.w, l.h);
		if (l.file)
			snprintf(a + n, sizeof(a) - (size_t)n, "from a file");
		else if (l.whole)
			snprintf(a + n, sizeof(a) - (size_t)n, "all in memory");
		else if (l.read_gap > 0)
			/* (the reads' gap beside the rate: STinG gives its window, 5840
			   bytes, each read at most, so 60 ms apart is 95 KB/s at most) */
			snprintf(a + n, sizeof(a) - (size_t)n, "%s %ld KB/s, top %ld; reads %ld ms", l.udp == 1 ? "UDP" : "TCP",
				 (l.rate + 512) / 1024, (l.rate_most + 512) / 1024, l.read_gap);
		else
			snprintf(a + n, sizeof(a) - (size_t)n, "%s %ld KB/s", l.udp == 1 ? "UDP" : "TCP", (l.rate + 512) / 1024);
	}
	lw_foot(a);
}

static void look(void)
{
	looked = 1;
	player_load(&l);
	if (nf_on) {
		char d[140];
		snprintf(d, sizeof(d), "EVIDEO load cpu %d frames %ld late %ld ready %ld kept %ld bytes %ld rate %ld gap %ld\n",
			 l.cpu, l.shown10, l.late, l.ready_ms, l.kept_ms, l.kept_bytes, l.rate, l.read_gap);
		nf_debug(d);		/* (the rigs') */
	}
	draw_part(0);
	part = 1;
}

static int place(short *x, short *y) { return prefs_loadwindow(x, y); }
static void set_place(short x, short y, int open) { prefs_set_loadwindow(x, y, open); }
static int small_view(void) { return prefs_loadwindow_line(); }
static void set_small(int on) { prefs_set_loadwindow_line(on); }

int perf_open(void)
{
	rows[0].label = cpu_name();
	def.rows = rows;
	def.nrows = 4;
	def.lab_cols = 16;		/* ("of 12.5; 12 late", the Frames row's second line) */
	def.nf = "EVIDEO load";
	def.foot = "Nothing plays.";
	def.look = look;
	def.watch = player_load_watch;
	def.forget = draw_forget;
	def.place = place;
	def.set_place = set_place;
	def.small_view = small_view;
	def.set_small_view = set_small;
	ready_cap = -1;
	ready_seen = 0;
	part = 3;
	return lw_open(&def);
}

int perf_message(short *msg) { return lw_message(msg); }
void perf_quitting(void) { lw_quitting(); }
int perf_button(const AEVENT *ev, void (*idle)(void), void (*msg)(short *m)) { return lw_button(ev, idle, msg); }

int perf_step(void)
{
	looked = 0;
	lw_step();
	if (looked)
		return 1;
	if (part < 3 && lw_is_open()) {
		draw_part(part++);
		return 1;
	}
	part = 3;
	return 0;
}
