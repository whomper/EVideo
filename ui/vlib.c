/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vlib.c - File > Library... (vlib.h): libgem's host for EVideo. The
 * tabs are a table here: Continue watching, Movies, Shows (decided 7 Dec
 * 2026); EVideo plays one video at a time, so
 * the window has no Add and a season only opens (libwin.h's list 0). A
 * video handed over is played by its line ("jellyfin:<id>") from where it
 * was stopped; player.c asks the Gateway for it with jf= and the key (in
 * no address but that request to the Gateway on the home network, and in
 * no log). The account is kept in the INF (prefs.c's LIB... keys), the
 * password nowhere. While the window's requests wait, the sound is fed
 * from memory (player_feed: nothing read from the network, no alert).
 */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "plat.h"
#include "medialib.h"
#include "libjf.h"
#include "libwin.h"
#include "libgem.h"
#include "player.h"
#include "prefs.h"
#include "evlog.h"
#include "vlib.h"

extern const char app_version[];

/* the tabs (decided 7 Dec 2026) */
static const ML_TAB tabs[] = {
	{ "Continue watching", MQ_RESUME, MM_VIDEO, 0 },
	{ "Movies", MQ_MOVIES, 0, 0 },
	{ "Shows", MQ_SERIES, 0, 0 },
};

static const ML_WINOPS *ops(char *why, int wn)
{
	(void)why, (void)wn;
	return &ml_winops;
}

static int adapter(void) { return prefs_lib_platform(); }
static ML_ACCOUNT *account(void) { return prefs_lib_account(); }
static void account_saved(void) { prefs_lib_saved(); }
static int place(short *x, short *y, short *w, short *h) { return prefs_libwindow(x, y, w, h); }
static void set_place(short x, short y, short w, short h, int open) { prefs_set_libwindow(x, y, w, h, open); }
static const char *dir(void) { return app_dir(); }
static void log_line(const char *s) { evlog("library: %s", s); }

static int net(char *why, int wn)
{
	if (net_init())
		return 1;
	snprintf(why, (size_t)wn, "There is no network: start STinG or MiNTnet first.");
	return 0;
}

/* one video at a time (list 0): played from where it was stopped, or
   from the start once watched to its end */
static int play(const char *const *lines, const ML_ITEM *const *items, int n, int how)
{
	char id[ML_ID];
	(void)how;
	if (n < 1 || !lib_line(lines[0], id))
		return 1;
	player_play(lines[0], items[0]->played ? 0 : (unsigned long)(items[0]->resume_ms > 0 ? items[0]->resume_ms : 0));
	/* (the video's window on top, over the library's: what was chosen is
	   seen; the library a click or Shift+^L away) */
	{
		short wh = main_window();
		if (wh > 0) {
			wind_set(wh, WF_TOP, wh, 0, 0, 0);
			player_topped(1);
		}
	}
	return 1;
}

static const ML_GEMDEF def = {
	.app = "EVideo",
	.version = app_version,
	.tabs = tabs,
	.ntabs = (int)(sizeof(tabs) / sizeof(tabs[0])),
	.title = " Library ",
	.nf = "EVIDEO library window",
	.no_window = 0,
	.ops = ops,
	.adapter = adapter,
	.account = account,
	.account_saved = account_saved,
	.place = place,
	.set_place = set_place,
	.play = play,
	.net = net,
	.feed = player_feed,
	.dir = dir,
	.log = log_line,
	.forget = draw_forget,
	.text = 0,
	.font_back = 0,
	.fcw = 0, .fch = 0, .fsys = 1,
	.soft = 0,
	.list = 0,
};

void lib_init(void)
{
	ml_register(&ml_jellyfin);
	mlg_init(&def);
	if (prefs_libwindow_open() && prefs_lib_platform())
		mlg_open();	/* (open at the end before: where it was) */
}

void lib_open(void) { mlg_open(); }
int lib_message(short *msg) { return mlg_message(msg); }
int lib_key(const AEVENT *ev) { return mlg_key(ev); }
int lib_button(const AEVENT *ev, void (*idle)(void), void (*msg)(short *m)) { return mlg_button(ev, idle, msg); }
/* the library's rows and pictures fetched and drawn only while no video plays
   (decided 13 Dec 2026: the library window still while a video plays, open
   or not; its fetches took the video's network and turns): paused, stopped
   or ended, it goes on */
void lib_step(void)
{
	int st = player_state();
	/* (only with no video under way: stopped or ended. Paused too it waited:
	   each pause fetched and made a row's picture again, and the next start
	   waited on it, 5.7 s on a Falcon at 256 colours, 14 Dec 2026) */
	if (st != PS_IDLE && st != PS_ENDED)
		return;
	mlg_step();
}
int lib_is_open(void) { return mlg_is_open(); }
void lib_quitting(void) { mlg_quitting(); }
void lib_palette(void) { mlg_palette_changed(); }

int lib_line(const char *line, char *id)
{
	const ML_ADAPTER *a = ml_line_id(line, id);
	return a != 0;
}

const char *lib_key_of(void)
{
	return prefs_lib_account()->token;
}

void lib_report(const char *line, unsigned long at_ms, int ended)
{
	char why[100];
	if (!prefs_lib_platform() || !prefs_lib_account()->token[0])
		return;
	if (mlg_report(line, (long)at_ms, ended, why, (int)sizeof(why)))
		evlog("library: told where it stopped: %lu s%s", at_ms / 1000, ended ? ", watched to its end" : "");
	else
		evlog("library: where it stopped not told: %s", why);
}

int lib_signin(int platform, ML_ACCOUNT *a, const char *password, char *why, int wn)
{
	return mlg_signin(platform, a, password, why, wn);
}
