/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * perfwin.c - EPlay's Performance window on common's engine (loadwin.h):
 * EPlay's rows and its real figures (play_load), the drawing common's.
 * The rigs' lines (tests/hatari/load_test.py) are EPlay's as before: the
 * engine gives "EPLAY load window ..." and "EPLAY load height ...", the
 * look here "EPLAY load cpu ..." and "EPLAY load scale ...".
 */
#include <stdio.h>
#include <string.h>
#include "tos.h"
#include "gem.h"
#include "ui.h"
#include "prefs.h"
#include "play.h"
#include "perfwin.h"
#include "loadwin.h"

static LW_ROW rows[3];
static LW_DEF def;
static int has_dsp;
static long ldw_cap, ldw_seen;

static const char *cpu_name(void)
{
#ifdef EPLAY_FB
	return "ColdFire";
#elif defined(EPLAY_ST)
	return "68000";
#else
	long c = get_cookie(0x5F435055L);	/* '_CPU' */
	return c >= 60 ? "68060" : c >= 40 ? "68040" : c >= 30 ? "68030" : c >= 20 ? "68020" : "68000";
#endif
}

static void look(void)
{
	PLAYLOAD l;
	char s[32], f[64], fig[16], sfig[16], end[12];
	long ms, most;
	int lr = has_dsp ? 2 : 1;
	play_load(&l);
	if (nf_on) {
		char d[96];
		snprintf(d, sizeof(d), "EPLAY load cpu %d dsp %d (%s) lead %ld of %ld\n", l.cpu, l.dsp, l.dsp_what, l.lead_ms,
			 l.lead_most);
		nf_debug(d);		/* (the rigs') */
	}
	lw_meter(0, l.cpu, 0, 0);
	if (has_dsp) {
		if (l.voices > 0)
			snprintf(s, sizeof(s), "synth: %d of %d voices", l.voices, l.of);
		else if (l.dsp_what[0])
			snprintf(s, sizeof(s), "%s", l.dsp_what);
		else
			snprintf(s, sizeof(s), "%s", l.cpu < 0 ? "" : "not in use");
		lw_sub(1, s);
		lw_meter(1, l.dsp, 0, 0);
	}
	ms = l.lead_ms >= 0 ? l.lead_ms / 100 * 100 : -1;
	if (l.lead_most != ldw_cap || l.lead_ms < 0) {
		ldw_cap = l.lead_most;
		ldw_seen = 0;
	}
	if (l.lead_ms > ldw_seen)
		ldw_seen = l.lead_ms;
	most = lw_scale_ms(ldw_seen, ldw_cap);
	if (nf_on) {
		char d[48];
		snprintf(d, sizeof(d), "EPLAY load scale %ld\n", most);
		nf_debug(d);
	}
	snprintf(fig, sizeof(fig), "%2ld.%ld s", ms / 1000, ms % 1000 / 100);
	snprintf(sfig, sizeof(sfig), "%ld.%lds", ms / 1000, ms % 1000 / 100);
	if (most >= 60000 && !(most % 60000))
		snprintf(end, sizeof(end), "%ld min", most / 60000);
	else
		snprintf(end, sizeof(end), "%ld s", (most + 500) / 1000);
	lw_bar(lr, ms, most, fig, sfig, most > 0 ? end : 0);
	if (l.cpu < 0)
		snprintf(f, sizeof(f), "Nothing plays.");
	else if (l.voices > 0 && l.voices < l.of)
		snprintf(f, sizeof(f), "Fewer voices for now: the oldest give way.");
	else
		snprintf(f, sizeof(f), "Click for one line.");
	lw_foot(f);
}

static int place(short *x, short *y) { return settings_loadwindow(x, y); }
static void set_place(short x, short y, int open) { settings_set_loadwindow(x, y, open); }
static int small_view(void) { return settings_loadwindow_line(); }
static void set_small(int on) { settings_set_loadwindow_line(on); }

int loadw_open(void)
{
	int n = 0;
#if defined(EPLAY_ST) || defined(EPLAY_FB)
	has_dsp = 0;
#else
	has_dsp = (get_cookie(0x5F4D4348L) >> 16) == 3;	/* '_MCH': a Falcon */
#endif
	rows[n].kind = LW_METER, rows[n].label = cpu_name(), rows[n].small = 0, rows[n].sub = 0, rows[n].green = 0, n++;
	if (has_dsp)
		rows[n].kind = LW_METER, rows[n].label = "DSP", rows[n].small = 0, rows[n].sub = 1, rows[n].green = 0, n++;
	rows[n].kind = LW_BAR, rows[n].label = "Music ready", rows[n].small = "Ready", rows[n].sub = 0, rows[n].green = 0, n++;
	def.rows = rows;
	def.nrows = n;
	def.lab_cols = (short)(has_dsp ? 23 : 13);
	def.nf = "EPLAY load";
	def.foot = "Nothing plays.";
	def.look = look;
	def.watch = play_load_watch;
	def.forget = draw_forget;
	def.place = place;
	def.set_place = set_place;
	def.small_view = small_view;
	def.set_small_view = set_small;
	ldw_cap = -1;
	ldw_seen = 0;
	return lw_open(&def);
}
void loadw_close(void) { lw_close(); }
int loadw_is_open(void) { return lw_is_open(); }
int loadw_message(short *msg) { return lw_message(msg); }
void loadw_step(void) { lw_step(); }
void loadw_quitting(void) { lw_quitting(); }
int loadw_button(const AEVENT *ev, void (*idle)(void), void (*msg)(short *m)) { return lw_button(ev, idle, msg); }
