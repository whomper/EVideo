/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * prefs.c - evideo.inf and the Settings dialog (guidelines 6.1).
 *
 * The INF is plain text beside evideo.prg: a setting's ; notes, its
 * NAME=value line, an empty line. It is read once and written back only
 * when something changed (decided 12 Nov 2026), keeping every comment and
 * every line EVideo doesn't know, through futil.c's pf_save (written to
 * evideo.in$, then renamed over evideo.inf).
 *
 * Settings has the pages decided 6 Dec 2026: Picture and Gateway (Sound
 * comes with the sound, 0.3). No explanations in the dialog (decided 3
 * Dec 2026): they are the help file's.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "plat.h"
#include "alert.h"
#include "settings.h"
#include "prefs.h"
#include "direct.h"
#include "vsound.h"
#include "evlog.h"
#include "vlib.h"
#include "medialib.h"
#include "snd.h"
#include "urlhist.h"

#define INF_MAX 8192
#define PREFS_URL_MAX 400
#define URL_RECENT 10		/* the last addresses opened (EPlay's ten) */

static struct {
	short size, colours, fps, own, log, direct;
	char gate[64];
	char port[6];
	char last[PREFS_URL_MAX];
	short wx, wy, have_window;
	short sysfsel;			/* "Use the system file selector" (guidelines 5.12) */
	char folder[128];		/* the folder last opened from or saved to */
	short lx, ly, have_lw, lw_open, lw_line;	/* the Performance window's: LOADWINDOW=x,y,open,one line (EPlay's) */
	short sound, quality;		/* Sound: on; its Quality (vsound.h's VQ_*) */
	short volume;			/* the strip's volume, 0 to SND_VOL_MAX */
	short asize, afps;		/* what Auto found fits (AUTO=size,fps): 0 nothing measured yet */
	short udp;			/* UDP: by UDP where it works, else TCP; Settings' Network (decided 13 Dec 2026) */
	short codebook;			/* CODEBOOK: the codebook's frames; Settings' Frames, Original the default
					   (decided 13 Dec 2026: the original looked more natural) */
	short sauto;			/* SOUNDAUTO: the quality taken down when the network is short (decided
					   13 Dec 2026: the picture comes before the sound), on */
	short tiles;			/* TILES: the tiles' frames (1) where the Gateway's gauge says they serve; an INF key only (Settings' place and words are decided later) */
} o = { SIZE_AUTO, COL_SCREEN, FPS_AUTO, 1, 0, 0, "", "8780", "", 0, 0, 0, 0, "", 0, 0, 0, 0, 0, 1, -1, SND_VOL_MAX, 0, 0, 1, 0,
	1, 0 };

/* the library (File > Library..., vlib.c): its platform (0 none, 1
   Jellyfin: ml_adapter's number), the account (EPlay's keys: LIBRARY,
   LIBSERVER, LIBUSER, LIBUID, LIBKEY, LIBDEVICE, LIBVIEW; the password
   nowhere), the window's place (LIBWINDOW=x,y,w,h,open) */
static short lib_plat;
static ML_ACCOUNT lib_acct;
static short lw_x, lw_y, lw_w, lw_h, lw_have, lw_open2;

static char path[200];
static char *inf;		/* the file as read: written back with its lines changed */
static long inf_len;
static int dirty;
static char recent_buf[URL_RECENT][PREFS_URL_MAX];
/* (common's urlhist: URL1, the newest, to URL10; set up here, not by
   uh_init, whose clearing of the 4 KB the program's start already did,
   6 ms of an 8 MHz ST's start, as EPlay's) */
static URLHIST recent = { &recent_buf[0][0], URL_RECENT, PREFS_URL_MAX };

/* ---- the file ---- */

/* a line's value for KEY=, or 0 */
static const char *get(const char *key, char *out, int n)
{
	const char *p = inf;
	size_t kl = strlen(key);
	if (!p)
		return 0;
	while (*p) {
		const char *e = p;
		while (*e && *e != '\r' && *e != '\n')
			e++;
		if (*p != ';' && !strncmp(p, key, kl) && p[kl] == '=') {
			int k = 0;
			p += kl + 1;
			while (p < e && k < n - 1)
				out[k++] = *p++;
			out[k] = 0;
			return out;
		}
		p = e;
		while (*p == '\r' || *p == '\n')
			p++;
	}
	return 0;
}

static int num(const char *key, int lo, int hi, int def)
{
	char v[16];
	int n;
	if (!get(key, v, sizeof(v)) || v[0] < '0' || v[0] > '9')
		return def;
	n = atoi(v);
	return n < lo || n > hi ? def : n;
}

/* SIZE= and AUTO='s size: 640x400 4 as before 480x300 came (decided 10 Dec
   2026), 480x300 5; here in their order (SIZE_480 4, SIZE_640 5). Its own
   inverse */
static int inf_size(int s)
{
	return s == 4 ? 5 : s == 5 ? 4 : s;
}

void prefs_read(void)
{
	const char *dir = app_dir();
	char v[PREFS_URL_MAX];
	snprintf(path, sizeof(path), "%sevideo.inf", dir);
	inf = pf_load(path, &inf_len);
	if (!inf)
		return;
	nf_on = num("NATFEATS", 0, 1, 0);	/* (the rigs' alone: guidelines 1.2) */
	nf_log = num("NFLOG", 0, 1, 0);		/* (the EtherNEC rig's: the log's lines on the console, not its floppy) */
	o.size = (short)inf_size(num("SIZE", 0, 5, SIZE_AUTO));
	o.colours = (short)num("COLOURS", 0, 2, COL_SCREEN);
	o.fps = (short)num("FPS", 0, 4, FPS_AUTO);
	o.own = (short)num("OWNCOLOURS", 0, 1, 1);
	o.log = (short)num("LOG", 0, 1, 0);
	o.sysfsel = (short)num("SYSFSEL", 0, 1, 0);
	o.sound = (short)num("SOUND", 0, 1, 1);
	o.udp = (short)num("UDP", 0, 1, 1);
	o.codebook = (short)num("CODEBOOK", 0, 1, 0);
	o.tiles = (short)num("TILES", 0, 1, 0);
	o.sauto = (short)num("SOUNDAUTO", 0, 1, 1);
	o.direct = (short)num("ROUTE", 0, 1, 0);
	/* (SOUNDQUALITY in the list's order since 0.9, 12-bit first; 0.8's
	   QUALITY not read: its default, 8-bit mono, was saved with every INF,
	   and a Falcon now starts on 12-bit mono. None: the machine's default) */
	o.quality = (short)num("SOUNDQUALITY", 0, VQ_N - 1, -1);
	o.volume = (short)num("VOLUME", 0, SND_VOL_MAX, SND_VOL_MAX);
	if (get("AUTO", v, 16) && strchr(v, ',')) {
		int a = atoi(v), f = atoi(strchr(v, ',') + 1);
		if (a >= 1 && a <= 5 && f >= 1 && f <= 4)
			o.asize = (short)inf_size(a), o.afps = (short)f;
	}
	lib_plat = (short)num("LIBRARY", 0, 1, 0);
	get("LIBSERVER", lib_acct.server, sizeof(lib_acct.server));
	get("LIBUSER", lib_acct.user, sizeof(lib_acct.user));
	get("LIBUID", lib_acct.uid, sizeof(lib_acct.uid));
	get("LIBKEY", lib_acct.token, sizeof(lib_acct.token));
	get("LIBDEVICE", lib_acct.device, sizeof(lib_acct.device));
	lib_acct.views = num("LIBVIEW", 0, 255, 0);
	lib_acct.kbps = 192;
	if (get("LIBWINDOW", v, 48) && strchr(v, ',')) {
		short f[5] = { 0, 0, 0, 0, 0 };
		const char *c = v;
		int i;
		for (i = 0; i < 5 && c; i++) {
			f[i] = (short)atoi(c);
			c = strchr(c, ',');
			if (c)
				c++;
		}
		lw_x = f[0], lw_y = f[1], lw_w = f[2], lw_h = f[3], lw_open2 = (short)(f[4] == 1), lw_have = 1;
	}
	if (get("FOLDER", v, sizeof(o.folder)))
		strcpy(o.folder, v);
	if (get("GATE", v, sizeof(o.gate)))
		strcpy(o.gate, v);
	if (get("GATEPORT", v, sizeof(o.port)))
		strcpy(o.port, v);
	if (get("ADDRESS", v, sizeof(o.last)))
		strcpy(o.last, v);
	/* URL1 to URL10 in one pass over the file: ten get()s, each a whole pass
	   for a key that isn't there, made an 8 MHz ST's start 35 ms slower */
	{
		const char *q = inf;
		while (*q) {
			const char *e = q;
			while (*e && *e != '\r' && *e != '\n')
				e++;
			if (q[0] == 'U' && q[1] == 'R' && q[2] == 'L' && q[3] >= '1' && q[3] <= '9') {
				int i = q[3] - '0', k = 0;
				const char *d = q + 4;
				if (*d >= '0' && *d <= '9')
					i = i * 10 + (*d++ - '0');
				if (*d == '=' && i >= 1 && i <= URL_RECENT) {
					for (d++; d < e && k < (int)sizeof(v) - 1;)
						v[k++] = *d++;
					v[k] = 0;
					uh_set(&recent, i - 1, v);
				}
			}
			q = e;
			while (*q == '\r' || *q == '\n')
				q++;
		}
	}
	if (get("WINDOW", v, 32) && strchr(v, ',')) {
		o.wx = (short)atoi(v);
		o.wy = (short)atoi(strchr(v, ',') + 1);
		o.have_window = 1;
	}
	if (get("LOADWINDOW", v, 32) && strchr(v, ',')) {
		const char *c = strchr(v, ',') + 1;
		o.lx = (short)atoi(v);
		o.ly = (short)atoi(c);
		o.have_lw = 1;
		if ((c = strchr(c, ',')) != 0) {
			o.lw_open = (short)(atoi(c + 1) == 1);
			if ((c = strchr(c + 1, ',')) != 0)
				o.lw_line = (short)(atoi(c + 1) == 1);
		}
	}
}

/* one setting's paragraph for a key the file hasn't got yet */
static const char *note(const char *key)
{
	if (!strcmp(key, "GATE"))
		return "; The Gateway's address (its video service, port GATEPORT)";
	if (!strcmp(key, "GATEPORT"))
		return "; The Gateway's video service's port: 8780";
	if (!strcmp(key, "SIZE"))
		return "; The picture's size: 0 Auto, 1 160x96, 2 240x144, 3 320x200, 5 480x300, 4 640x400";
	if (!strcmp(key, "COLOURS"))
		return "; Colours: 0 the screen's, 1 grey, 2 black and white";
	if (!strcmp(key, "FPS"))
		return "; Frames a second: 0 Auto, 1 6.25, 2 10, 3 12.5, 4 25";
	if (!strcmp(key, "OWNCOLOURS"))
		return "; With 16 or 4 colours, the video's own while its window is on top: 1 yes, 0 no";
	if (!strcmp(key, "ADDRESS"))
		return "; The last video's address";
	if (!strcmp(key, "URL1"))
		return "; Open URL: the last videos opened, the newest first (URL1 to URL10)";
	if (!strcmp(key, "WINDOW"))
		return "; The window's place: x,y";
	if (!strcmp(key, "LOG"))
		return "; Write a log (evideo.log): 1 yes, 0 no";
	if (!strcmp(key, "SYSFSEL"))
		return "; Use the system file selector: 1 yes, 0 no (the family's file dialog)";
	if (!strcmp(key, "FOLDER"))
		return "; The folder a video was last opened from or saved to";
	if (!strcmp(key, "SOUND"))
		return "; Sound: 1 on, 0 off";
	if (!strcmp(key, "UDP"))
		return "; Network: 1 UDP where it works (else TCP), the default; 0 TCP always";
	if (!strcmp(key, "CODEBOOK"))
		return "; Frames: 0 Original, the default; 1 Codebook (fewer bytes)";
	if (!strcmp(key, "TILES"))
		return "; 8 x 8 tiles in the stream where the Gateway finds they serve the film: 1 yes; 0 no, the default";
	if (!strcmp(key, "SOUNDAUTO"))
		return "; The sound's quality lowered when the network is short: 1 yes, the default; 0 no";
	if (!strcmp(key, "ROUTE"))
		return "; Play through: 0 the Gateway, 1 Direct (an MP4's address decoded on this Atari)";
	if (!strcmp(key, "SOUNDQUALITY"))
		return "; The sound's quality: 0 12-bit mono 12.5 kHz, 1 12-bit mono 25 kHz, 2 12-bit stereo 25 kHz,\r\n"
		       "; 3 Compact mono 12.5 kHz, 4 8-bit mono 12.5 kHz, 5 8-bit mono 25 kHz, 6 8-bit stereo 12.5 kHz,\r\n"
		       "; 7 8-bit stereo 25 kHz, 8 16-bit stereo 12.5 kHz, 9 16-bit stereo 25 kHz, 10 16-bit stereo 49 kHz\r\n"
		       "; (12-bit and Compact: played as 16-bit); none: 12-bit mono where 16-bit plays, else 8-bit mono";
	if (!strcmp(key, "LIBRARY"))
		return "; The library (File > Library...): 0 none, 1 Jellyfin; its server, user and key below";
	if (!strcmp(key, "LIBWINDOW"))
		return "; The library window's place: x,y,w,h, 1 if it was open at the end";
	if (!strcmp(key, "AUTO"))
		return "; What Auto measured fits, as size,fps (the numbers of SIZE and FPS): EVideo writes it";
	if (!strcmp(key, "VOLUME"))
		return "; The volume: 0 silent to 24 full";
	if (!strcmp(key, "LOADWINDOW"))
		return "; The Performance window's place: x,y, 1 if it was open at the end, 1 if one line";
	return 0;
}

/* KEY=value into the file's text: the line replaced, or a new paragraph */
static void put(char **text, long *len, const char *key, const char *val)
{
	char *p = *text, *n;
	size_t kl = strlen(key);
	long nl;
	while (p && *p) {
		char *e = p;
		while (*e && *e != '\r' && *e != '\n')
			e++;
		if (*p != ';' && !strncmp(p, key, kl) && p[kl] == '=') {
			long a = (long)(p - *text) + (long)kl + 1, b = (long)(e - *text);
			nl = *len - (b - a) + (long)strlen(val);
			n = malloc((size_t)nl + 1);
			if (!n)
				return;
			memcpy(n, *text, (size_t)a);
			strcpy(n + a, val);
			memcpy(n + a + strlen(val), *text + b, (size_t)(*len - b) + 1);
			free(*text);
			*text = n;
			*len = nl;
			return;
		}
		p = e;
		while (*p == '\r' || *p == '\n')
			p++;
	}
	{
		const char *c = note(key);
		nl = *len + (long)strlen(val) + (long)kl + (c ? (long)strlen(c) : 0) + 8;
		n = malloc((size_t)nl + 1);
		if (!n)
			return;
		snprintf(n, (size_t)nl + 1, "%s%s%s%s%s=%s\r\n\r\n", *text ? *text : "", c ? c : "", c ? "\r\n" : "",
			 "", key, val);
		free(*text);
		*text = n;
		*len = (long)strlen(n);
	}
}

void prefs_flush(void)
{
	char *t;
	long n;
	char v[32];
	if (!dirty || !path[0])
		return;
	n = inf ? inf_len : 0;
	t = malloc((size_t)n + 1);
	if (!t)
		return;
	if (inf)
		memcpy(t, inf, (size_t)n + 1);
	else
		t[0] = 0;
	put(&t, &n, "GATE", o.gate);
	put(&t, &n, "GATEPORT", o.port);
#define PUTN(k, x) do { snprintf(v, sizeof(v), "%d", (int)(x)); put(&t, &n, k, v); } while (0)
	PUTN("SIZE", inf_size(o.size));
	PUTN("COLOURS", o.colours);
	PUTN("FPS", o.fps);
	PUTN("OWNCOLOURS", o.own);
	PUTN("LOG", o.log);
	PUTN("SYSFSEL", o.sysfsel);
	PUTN("SOUND", o.sound);
	PUTN("UDP", o.udp);
	PUTN("CODEBOOK", o.codebook);
	PUTN("TILES", o.tiles);
	PUTN("SOUNDAUTO", o.sauto);
	PUTN("ROUTE", o.direct);
	if (o.quality >= 0)
		PUTN("SOUNDQUALITY", o.quality);
	PUTN("VOLUME", o.volume);
	if (o.asize) {
		snprintf(v, sizeof(v), "%d,%d", inf_size(o.asize), o.afps);
		put(&t, &n, "AUTO", v);
	}
	PUTN("LIBRARY", lib_plat);
	put(&t, &n, "LIBSERVER", lib_acct.server);
	put(&t, &n, "LIBUSER", lib_acct.user);
	put(&t, &n, "LIBUID", lib_acct.uid);
	put(&t, &n, "LIBKEY", lib_acct.token);
	put(&t, &n, "LIBDEVICE", lib_acct.device);
	PUTN("LIBVIEW", lib_acct.views);
	if (lw_have) {
		char lwv[48];
		snprintf(lwv, sizeof(lwv), "%d,%d,%d,%d,%d", lw_x, lw_y, lw_w, lw_h, lw_open2);
		put(&t, &n, "LIBWINDOW", lwv);
	}
	if (o.folder[0])
		put(&t, &n, "FOLDER", o.folder);
	put(&t, &n, "ADDRESS", o.last);
	{
		int i;
		for (i = 0; i < uh_count(&recent); i++) {
			char k[8];
			snprintf(k, sizeof(k), "URL%d", i + 1);
			put(&t, &n, k, uh_get(&recent, i));
		}
	}
	if (o.have_window) {
		snprintf(v, sizeof(v), "%d,%d", o.wx, o.wy);
		put(&t, &n, "WINDOW", v);
	}
	if (o.have_lw) {
		snprintf(v, sizeof(v), "%d,%d,%d,%d", o.lx, o.ly, o.lw_open, o.lw_line);
		put(&t, &n, "LOADWINDOW", v);
	}
	if (pf_save(path, t, (long)strlen(t)) == 0) {
		free(inf);
		inf = t;
		inf_len = (long)strlen(t);
		dirty = 0;
	} else
		free(t);
}

/* ---- the values ---- */

int prefs_size(void) { return o.size; }
int prefs_colours(void) { return o.colours; }
int prefs_fps(void) { return o.fps; }
int prefs_own_colours(void) { return o.own; }
const char *prefs_gate(void) { return o.gate; }
const char *prefs_last(void) { return o.last; }
int prefs_log(void) { return o.log; }
int prefs_sysfsel(void) { return o.sysfsel; }
int prefs_sound(void) { return o.sound; }
int prefs_udp(void) { return o.udp; }
int prefs_codebook(void) { return o.codebook; }
int prefs_tiles(void) { return o.tiles; }
int prefs_sound_auto(void) { return o.sauto; }
int nf_log;
int prefs_direct(void) { return o.direct; }
int prefs_quality(void) { return o.quality; }
int prefs_volume(void) { return o.volume; }

int prefs_lib_platform(void) { return lib_acct.token[0] ? lib_plat : 0; }
ML_ACCOUNT *prefs_lib_account(void) { return &lib_acct; }
void prefs_lib_saved(void) { dirty = 1; }

int prefs_libwindow(short *x, short *y, short *w, short *h)
{
	if (!lw_have || lw_w < 64 || lw_h < 32)
		return 0;
	*x = lw_x, *y = lw_y, *w = lw_w, *h = lw_h;
	return 1;
}

int prefs_libwindow_open(void) { return lw_have && lw_open2; }

void prefs_set_libwindow(short x, short y, short w, short h, int open)
{
	if (!lw_have || x != lw_x || y != lw_y || w != lw_w || h != lw_h || open != lw_open2) {
		lw_x = x, lw_y = y, lw_w = w, lw_h = h, lw_open2 = (short)open, lw_have = 1;
		dirty = 1;
	}
}

void prefs_auto(int *size, int *fps)
{
	*size = o.asize;
	*fps = o.afps;
}

void prefs_set_auto(int size, int fps)
{
	if (size != o.asize || fps != o.afps) {
		o.asize = (short)size, o.afps = (short)fps;
		dirty = 1;
	}
}

void prefs_set_volume(int v)
{
	if (v != o.volume) {
		o.volume = (short)v;
		dirty = 1;
	}
}
const char *prefs_folder(void) { return o.folder; }

void prefs_set_folder(const char *dir)
{
	if (strcmp(dir, o.folder)) {
		snprintf(o.folder, sizeof(o.folder), "%s", dir);
		dirty = 1;
	}
}

unsigned short prefs_port(void)
{
	long p = atol(o.port);
	return (unsigned short)(p > 0 && p <= 65535 ? p : 8780);
}

void prefs_set_last(const char *url)
{
	if (strcmp(url, o.last)) {
		snprintf(o.last, sizeof(o.last), "%s", url);
		dirty = 1;
	}
	if (uh_used(&recent, url))
		dirty = 1;
}

const URLHIST *prefs_recent(void) { return &recent; }

void prefs_set_log(int on)
{
	if (o.log != on) {
		o.log = (short)on;
		dirty = 1;
	}
}

int prefs_window(short *x, short *y)
{
	if (!o.have_window || o.wx < desk_x || o.wy < desk_y || o.wx >= desk_x + desk_w - 32 || o.wy >= desk_y + desk_h - 32)
		return 0;
	*x = o.wx, *y = o.wy;
	return 1;
}

void prefs_set_window(short x, short y)
{
	if (!o.have_window || x != o.wx || y != o.wy) {
		o.wx = x, o.wy = y, o.have_window = 1;
		dirty = 1;
	}
}

/* the Performance window's place, whether it was open, its view */
int prefs_loadwindow(short *x, short *y)
{
	if (!o.have_lw)
		return 0;
	*x = o.lx, *y = o.ly;
	return 1;
}

int prefs_loadwindow_open(void) { return o.have_lw && o.lw_open; }
int prefs_loadwindow_line(void) { return o.lw_line; }

void prefs_set_loadwindow(short x, short y, int open)
{
	if (!o.have_lw || x != o.lx || y != o.ly || open != o.lw_open) {
		o.lx = x, o.ly = y, o.lw_open = (short)open, o.have_lw = 1;
		dirty = 1;
	}
}

void prefs_set_loadwindow_line(int on)
{
	if (on != o.lw_line) {
		o.lw_line = (short)on;
		dirty = 1;
	}
}

/* ---- the dialog ---- */

static const char *const size_l[] = { "Auto", "160 x 96", "240 x 144", "320 x 200", "480 x 300", "640 x 400" };
static const char *const col_l[] = { "The screen's", "Grey", "Black and white" };
static const char *const fps_l[] = { "Auto", "6.25", "10", "12.5", "25" };
static const char *const route_l[] = { "Gateway", "Direct" };
static const char *const net_l[] = { "TCP", "UDP" };
static const char *const frames_l[] = { "Original", "Codebook" };
static short f_port;

static void page_picture(SETTINGS *s, short x, short y, void *user)
{
	short p;
	(void)y, (void)user;
	set_text(s, x, set_y(s, 0), "Size:");
	p = set_popup(s, (short)(x + 18), set_y(s, 0), 13, size_l, 6, &o.size);
	if (scr_h < 400) {
		set_popup_enable(s, p, SIZE_480, 0);
		set_popup_enable(s, p, SIZE_640, 0);
	}
	set_text(s, x, set_y(s, 1), "Colours:");
	set_popup(s, (short)(x + 18), set_y(s, 1), 17, col_l, 3, &o.colours);
	set_text(s, x, set_y(s, 2), "Frames a second:");
	set_popup(s, (short)(x + 18), set_y(s, 2), 8, fps_l, 5, &o.fps);
	set_text(s, x, set_y(s, 3), "Frames:");
	set_radio(s, (short)(x + 18), set_y(s, 3), 10, frames_l, 2, &o.codebook);
	set_tick(s, x, set_y(s, 4), "The video's own colours", &o.own);
	set_tick(s, x, set_y(s, 6), "Use the system file selector", &o.sysfsel);
}

/* Sound (the mock-up, docs/mockups/settings-sound.png): Sound on, its
   Quality from what this machine plays (the others greyed); all of it
   greyed on an Atari with no sound EVideo plays (a plain ST: D7) */
static const char *q_l[VQ_N];

static void page_sound(SETTINGS *s, short x, short y, void *user)
{
	short t, p, a;
	int i;
	(void)y, (void)user;
	for (i = 0; i < VQ_N; i++)
		q_l[i] = vs_label(i);
	o.quality = (short)vs_quality(o.quality);
	t = set_tick(s, x, set_y(s, 0), "Sound", &o.sound);
	set_text(s, x, set_y(s, 1), "Quality:");
	p = set_popup(s, (short)(x + 10), set_y(s, 1), 25, q_l, VQ_N, &o.quality);
	a = set_tick(s, x, set_y(s, 2), "Lower it when the network is short", &o.sauto);
	for (i = 0; i < VQ_N; i++)
		if (!vs_offered(i))
			set_popup_enable(s, p, (short)i, 0);
	if (!vs_machine()) {
		set_tick_enable(s, t, 0);
		set_tick_enable(s, a, 0);
		for (i = 0; i < VQ_N; i++)
			set_popup_enable(s, p, (short)i, 0);
	}
}

/* Library (EPlay's page, decided 28 Nov 2026, without its MP3 rate): the
   platform, the server, the user, the password (for Sign in only: never
   kept); Sign in works on a copy, taken on OK. The browser finds the
   videos beside the AERA Gateway (videogate reaches Jellyfin there) */
static short d_lplat;
static ML_ACCOUNT d_lacct;
static char d_lpass[64], d_lstate[24];
static const char *const lplat_lab[] = { "None", "Jellyfin" };

static void lib_state(void)
{
	snprintf(d_lstate, sizeof(d_lstate), "%s", d_lacct.token[0] ? "Signed in" : "Not signed in");
}

static void lib_signin_b(SETTINGS *s, void *user)
{
	char why[96];
	size_t n;
	(void)s, (void)user;
	if (!d_lplat) {
		alert(1, "[1][Choose the library's platform first.][ OK ]");
		return;
	}
	n = strlen(d_lacct.server);
	while (n && d_lacct.server[n - 1] == '/')
		d_lacct.server[--n] = 0;	/* (the server as typed, without a / at its end) */
	if (lib_signin(d_lplat, &d_lacct, d_lpass, why, sizeof(why))) {
		evlog("Settings: signed in to the library as %s", d_lacct.user);
		snprintf(d_lstate, sizeof(d_lstate), "Signed in");
	} else {
		evlog("Settings: the library's sign-in refused: %s", why);
		snprintf(d_lstate, sizeof(d_lstate), "Not signed in");
		alert(1, "[3][Not signed in: %.60s.][ OK ]", why);
	}
	memset(d_lpass, 0, sizeof(d_lpass));
}

static void page_library(SETTINGS *s, short x, short y, void *user)
{
	(void)y, (void)user;
	set_text(s, x, set_y(s, 0), "Platform:");
	set_popup(s, (short)(x + 10), set_y(s, 0), 12, lplat_lab, 2, &d_lplat);
	set_text(s, x, set_y(s, 2), "Server:");
	set_long(s, (short)(x + 10), set_y(s, 2), d_lacct.server, 30, (short)(sizeof(d_lacct.server) - 1), 0);
	set_text(s, x, set_y(s, 3), "User:");
	set_long(s, (short)(x + 10), set_y(s, 3), d_lacct.user, 20, (short)(sizeof(d_lacct.user) - 1), 0);
	set_text(s, x, set_y(s, 4), "Password:");
	set_long(s, (short)(x + 10), set_y(s, 4), d_lpass, 20, (short)(sizeof(d_lpass) - 1), '*');
	set_button(s, (short)(x + 10), set_y(s, 5), 10, "Sign in", lib_signin_b, 0);
	set_text(s, (short)(x + 22), set_y(s, 5), d_lstate);
	set_text(s, x, set_y(s, 7), "Jellyfin beside the AERA Gateway.");
}

static void page_gateway(SETTINGS *s, short x, short y, void *user)
{
	short r;
	(void)y, (void)user;
	set_text(s, x, set_y(s, 0), "Play through:");
	if (!dv_capable(0))
		o.direct = 0;
	r = set_radio(s, (short)(x + 18), set_y(s, 0), 10, route_l, 2, &o.direct);
	if (r && !dv_capable(0))
		set_radio_enable(s, r, 1, 0);	/* (Direct on the fast machines, with vdec.ovl beside the program) */
	set_text(s, x, set_y(s, 2), "Through the Gateway:");
	set_text(s, x, set_y(s, 3), "Address:");
	set_long(s, (short)(x + 10), set_y(s, 3), o.gate, 30, (short)(sizeof(o.gate) - 1), 0);
	set_text(s, x, set_y(s, 4), "Port:");
	f_port = set_field(s, (short)(x + 10), set_y(s, 4), o.port, 5, '9');
	set_text(s, x, set_y(s, 5), "Network:");
	set_radio(s, (short)(x + 10), set_y(s, 5), 6, net_l, 2, &o.udp);
}

static int check(SETTINGS *s, void *user)
{
	long p = atol(o.port);
	(void)user;
	if (!o.port[0] || (p > 0 && p <= 65535))
		return 1;
	alert(1, "[1][The port is a number from 1 to 65535.|The Gateway's video service listens|on 8780.][ OK ]");
	set_show(s, 3);
	set_focus(s, f_port);
	return 0;
}

/* (the rigs: where the dialog is, to click its pages) */
static void drawn(OBJECT *tree, short band)
{
	char l[60];
	(void)band;
	snprintf(l, sizeof(l), "EVIDEO settings %d %d %d %d\n", tree[0].ob_x, tree[0].ob_y, tree[0].ob_width,
		 tree[0].ob_height);
	nf_debug(l);
}

void prefs_dialog(void)
{
	static const SET_PAGE pages[] = { { "Picture", page_picture }, { "Sound", page_sound }, { "Library", page_library },
					  { "Gateway", page_gateway } };
	SET_DEF d;
	char before[sizeof(o)];
	memcpy(before, &o, sizeof(o));
	d_lplat = lib_plat;
	d_lacct = lib_acct;
	d_lpass[0] = 0;
	lib_state();
	memset(&d, 0, sizeof(d));
	d.title = "Settings";
	d.pages = pages;
	d.npages = 4;
	d.height = 16;		/* (the guidelines' 16 rows: with 14 the Picture page's last tick sat on the buttons' row) */
	d.check = check;
	settings_drawn = drawn;
	if (!settings_dialog(&d)) {
		memset(d_lpass, 0, sizeof(d_lpass));
		return;
	}
	if (d_lplat != lib_plat || memcmp(&d_lacct, &lib_acct, sizeof(lib_acct))) {
		lib_plat = d_lplat;
		lib_acct = d_lacct;
		dirty = 1;
	}
	if (!o.port[0])
		strcpy(o.port, "8780");
	if (memcmp(before, &o, sizeof(o)))
		dirty = 1;
}
