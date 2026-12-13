/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * main.c - EVideo: the menus, the window, the events (docs/DESIGN.md 4).
 * The window holds the picture at the top of its work area and the strip
 * of controls under it (decided 6 Dec 2026); its work area starts on a
 * multiple of 16 pixels across, so a frame's groups go straight into the
 * screen's words.
 */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "av.h"
#include "urldlg.h"
#include "bidi.h"
#include "click.h"
#include "text.h"
#include "mbar.h"
#include "alert.h"
#include "dialog.h"
#include "iconify.h"
#include "player.h"
#include "strip.h"
#include "crash.h"
#include "term.h"
#include "evlog.h"
#include "prefs.h"
#include "vsound.h"
#include "snd.h"
#include "busy.h"
#include "help.h"
#include "aboutbox.h"
#include "plat.h"
#include "vfile.h"
#include "perfwin.h"
#include "vlib.h"
#if __has_include("backrun.h")
#include "backrun.h"		/* (common's --back= round trip, guidelines 4.6) */
#else
static int back_arg(const char *w) { return w && w[0] == '-' && w[1] == '-'; }
static int back_quit(void) { return 0; }
#endif

short vdi_h, cw, ch, scr_w, scr_h, desk_x, desk_y, desk_w, desk_h, planes;
short gl_wchar, gl_hchar, ap_id;
extern const char app_version[];
void dlg_about(void);

enum { C_ABOUT = 1, C_OPEN, C_OPENFILE, C_SAVE, C_QUIT, C_PLAY, C_STOP, C_BACK, C_ON, C_SETTINGS, C_LOG, C_GUIDE, C_KEYS, C_PERF, C_LIBRARY };

static const MBAR_ITEM m_desk[] = {
	{ "About EVideo...", 0, C_ABOUT },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_file[] = {
	{ "Open...", "^O", C_OPENFILE },
	{ "Open URL...", "\x01^O", C_OPEN },
	{ "Library...", "\x01^L", C_LIBRARY },
	{ "Save as...", "\x01^S", C_SAVE },	/* (greyed till the whole video is in memory) */
	{ "-", 0, 0 },
	{ "Quit", "^Q", C_QUIT },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_view[] = {
	{ "Performance", 0, C_PERF },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_play[] = {
	{ "Play/Pause", "Space", C_PLAY },
	{ "Stop", "ClrHome", C_STOP },
	{ "10 s back", "\x04", C_BACK },
	{ "10 s on", "\x03", C_ON },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_options[] = {
	{ "Settings...", "^,", C_SETTINGS },
	{ "-", 0, 0 },
	{ "Write a log", 0, C_LOG },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_help[] = {
	{ "EVideo help", "Help", C_GUIDE },
	{ "Keys...", 0, C_KEYS },
	{ 0, 0, 0 }
};
static const MBAR_TITLE bar[] = {
	{ " EVideo ", m_desk },
	{ " File ", m_file },
	{ " View ", m_view },
	{ " Play ", m_play },
	{ " Options ", m_options },
	{ " Help ", m_help },
	{ 0, 0 }
};

#define KIND (NAME | CLOSER | MOVER | INFO)

static MBAR mb;
static short wh = -1, quit;
static GRECT work;		/* the window's work area */
static char title[AVS_TITLE_MAX + 16];
static char info[90], info_set[90];

void status(const char *s)
{
	char line[110];
	snprintf(info, sizeof(info), " %s", s);
	snprintf(line, sizeof(line), "EVIDEO status: %s\n", s);
	nf_debug(line);
	if (strncmp(s, "Playing: ", 9))	/* (not each second's time) */
		evlog("%s", s);
	if (wh > 0 && strcmp(info, info_set)) {
		strcpy(info_set, info);
		wind_set_str(wh, WF_INFO, info_set);
	}
}

/* the window's title: " EVideo " or " EVideo - TITLE " (WINDOWS.md) */
void main_title(const char *t)
{
	static char vis[sizeof(title)];	/* (the AES keeps the pointer: static) */
	short n;
	if (t && *t)
		snprintf(title, sizeof(title), " EVideo - %.100s ", t);
	else
		strcpy(title, " EVideo ");
	/* a Hebrew title in the order it is read, right to left (decided 7 Dec
	   2026): the line laid out by common's bidi, "EVideo -" first */
	n = (short)strlen(title);
	if (n < BIDI_MAX && bidi_has_rtl(title, n)) {
		bidi_visual(title, n, 0, vis);
		vis[n] = 0;
	} else
		strcpy(vis, title);
	if (wh > 0)
		wind_set_str(wh, WF_NAME, vis);
}

/* the work area's place: x on a multiple of 16 (the groups straight into
   the screen's words), the window on the desk */
static void place(short *bx, short *by, short ww, short wwh)
{
	short x, y, w, h, wx, wy, d;
	wind_calc(WC_BORDER, KIND, *bx, *by, ww, wwh, &x, &y, &w, &h);
	wind_calc(WC_WORK, KIND, x, y, w, h, &wx, &wy, &d, &d);
	(void)wy;
	x += ((wx + 15) & ~15) - wx;
	if (x + w > desk_x + desk_w)
		x -= 16 * ((x + w - desk_x - desk_w + 15) / 16);
	if (y + h > desk_y + desk_h)
		y = desk_y + desk_h - h;
	if (y < desk_y)
		y = desk_y;
	*bx = x, *by = y;
}

/* the window's work size: the picture and the strip under it */
static void work_size(short *w, short *h)
{
	short pw, ph;
	player_size(&pw, &ph);
	*w = pw > strip_min_width() ? pw : strip_min_width();
	*h = ph + strip_height();
}

static void layout(void)
{
	GRECT pic, st;
	wind_get(wh, WF_WORKXYWH, &work.x, &work.y, &work.w, &work.h);
	pic = work;
	pic.h = work.h - strip_height();
	st = work;
	st.y = pic.y + pic.h;
	st.h = strip_height();
	player_layout(&pic);
	strip_layout(&st);
	{
		char l[60];
		snprintf(l, sizeof(l), "EVIDEO work %d %d %d %d\n", work.x, work.y, work.w, work.h);
		nf_debug(l);
	}
}

/* the window again at the picture's size, where it is */
void main_resize(void)
{
	short x, y, w, h, ww, wwh, bx, by;
	if (wh <= 0)
		return;
	work_size(&ww, &wwh);
	wind_get(wh, WF_CURRXYWH, &x, &y, &w, &h);
	wind_calc(WC_BORDER, KIND, 0, 0, ww, wwh, &bx, &by, &w, &h);
	bx = x, by = y;
	place(&bx, &by, ww, wwh);
	wind_calc(WC_BORDER, KIND, 0, 0, ww, wwh, &x, &y, &w, &h);
	wind_set(wh, WF_CURRXYWH, bx, by, w, h);
	layout();
}

static void open_window(void)
{
	short ww, wwh, x, y, w, h, bx, by;
	work_size(&ww, &wwh);
	wind_calc(WC_BORDER, KIND, 0, 0, ww, wwh, &x, &y, &w, &h);
	bx = desk_x + (desk_w - w) / 2;
	by = desk_y + (desk_h - h) / 3;
	if (prefs_window(&x, &y)) {
		bx = x;
		by = y;
	}
	place(&bx, &by, ww, wwh);
	wh = wind_create(KIND, desk_x, desk_y, desk_w, desk_h);
	if (wh <= 0) {
		alert(1, "[3][EVideo: no window is free.|Close one and start it again.][ Quit ]");
		quit = 1;
		return;
	}
	main_title(0);
	wind_set_str(wh, WF_INFO, " ");
	wind_open(wh, bx, by, w, h);
	{
		char l[60];
		snprintf(l, sizeof(l), "EVIDEO window %d %d %d %d\n", bx, by, w, h);
		nf_debug(l);
	}
	info_set[0] = 0;
	status(info[0] ? info + 1 : "File > Open URL... to play a video.");
	layout();
}

/* the window's rectangles over area (0: all of it) */
void main_redraw(const GRECT *area)
{
	GRECT r, a = area ? *area : work;
	int took;
	if (wh <= 0)
		return;
	took = press_update_begin();	/* (a press tracked meanwhile: click.h) */
	graf_mouse(M_OFF, 0);
	wind_get(wh, WF_FIRSTXYWH, &r.x, &r.y, &r.w, &r.h);
	while (r.w && r.h) {
		GRECT c = r;
		if (rc_intersect(&a, &c)) {
			draw_forget();
			clip_on(&c);
			player_draw(&c);
			strip_draw(&c, STRIP_ALL);
			clip_off();
		}
		wind_get(wh, WF_NEXTXYWH, &r.x, &r.y, &r.w, &r.h);
	}
	graf_mouse(M_ON, 0);
	press_update_end(took);
}

/* 1 when the picture lies whole on the screen, in the window's first
   rectangle (none over it: the window on top, or the Performance window
   beside it on top): frames then go straight into the screen */
int main_whole(const GRECT *pic)
{
	short x, y, w, h;
	if (wh <= 0)
		return 0;
	wind_get(wh, WF_FIRSTXYWH, &x, &y, &w, &h);
	return x <= pic->x && y <= pic->y && x + w >= pic->x + pic->w && y + h >= pic->y + pic->h;
}

short main_window(void)
{
	return wh;
}

/* the items that can't apply greyed (guidelines 3.1): Save as... till the
   whole video is in memory */
static void menus(void)
{
	static int was = -1;
	int now = player_can_save();
	if (now != was) {
		menu_ienable(mb.tree, mbar_object(&mb, C_SAVE), now);
		was = now;
	}
}

/* Help > Keys...: EVideo's keys, as the menus and the guide have them */
static void keys_box(void)
{
	text_box("Keys",
		 "Space          Play or pause\n"
		 "Left, Right    10 seconds back, on\n"
		 "+, -           Volume up, down\n"
		 "ClrHome        Stop\n"
		 "Esc, Undo      Stop a video still coming\n"
		 "\n"
		 "^O             Open...\n"
		 "Shift+^O       Open URL...\n"
		 "Shift+^L       Library...\n"
		 "Shift+^S       Save as...\n"
		 "^,             Settings...\n"
		 "Help           EVideo help\n"
		 "^Q, ^U         Quit");
}

static void do_cmd(int c)
{
	switch (c) {
	case C_ABOUT:
		dlg_about();
		break;
	case C_OPEN:
		player_open_dialog();
		break;
	case C_OPENFILE:
		vfile_open();
		break;
	case C_SAVE:
		vfile_save();
		break;
	case C_QUIT:
		quit = 1;
		break;
	case C_PLAY:
		player_pause();
		break;
	case C_STOP:
		player_stop();
		break;
	case C_BACK:
		player_skip(-10);
		break;
	case C_ON:
		player_skip(10);
		break;
	case C_SETTINGS:
		prefs_dialog();
		break;
	case C_LOG:
		prefs_set_log(!prefs_log());
		evlog_switch(prefs_log());
		evlog("Write a log: on");
		menu_icheck(mb.tree, mbar_object(&mb, C_LOG), prefs_log());
		break;
	case C_GUIDE:
		/* evideo.hyp in the viewer that runs, else how to get one, with
		   the keys for what EVideo shows itself (guidelines 4.3; D10) */
		if (help_key(app_dir(), "evideo.hyp", 0, "Keys"))
			keys_box();
		break;
	case C_KEYS:
		keys_box();
		break;
	case C_PERF:
		perf_open();
		break;
	case C_LIBRARY:
		lib_open();
		break;
	}
}

static void on_key(const AEVENT *e)
{
	short a = KEY_ASCII(e->kreturn), s = KEY_SCAN(e->kreturn);
	int ctl = (e->kstate & K_CTRL) != 0, sh = (e->kstate & (K_LSHIFT | K_RSHIFT)) != 0;
	if (lib_key(e))
		return;					/* (typed into the library window: its Find, its rows) */
	if (ctl && sh && s == 0x26)			/* Shift+^L */
		do_cmd(C_LIBRARY);
	else if (ctl && (s == 0x10 || s == 0x16))	/* ^Q, ^U: quit (closing the only window) */
		do_cmd(C_QUIT);
	else if (ctl && sh && s == 0x18)		/* Shift+^O */
		do_cmd(C_OPEN);
	else if (ctl && s == 0x18)			/* ^O */
		do_cmd(C_OPENFILE);
	else if (ctl && sh && s == 0x1f)		/* Shift+^S */
		do_cmd(C_SAVE);
	else if (ctl && s == 0x33)			/* ^, */
		do_cmd(C_SETTINGS);
	else if (a == ' ')
		do_cmd(C_PLAY);
	else if (s == 0x47)				/* Clr Home */
		do_cmd(C_STOP);
	else if (s == 0x4b)
		do_cmd(C_BACK);
	else if (s == 0x4d)
		do_cmd(C_ON);
	else if (s == 0x62)				/* Help */
		do_cmd(C_GUIDE);
	else if ((a == '+' || a == '-') && vs_machine() && prefs_sound()) {
		/* the volume a step of the strip's (EPlay's + and -, decided 7 Dec 2026) */
		int v = prefs_volume() + (a == '+' ? 1 : -1);
		char l[40];
		v = v < 0 ? 0 : v > SND_VOL_MAX ? SND_VOL_MAX : v;
		prefs_set_volume(v);
		vs_volume(v);
		strip_update(STRIP_VOL);
		snprintf(l, sizeof(l), "EVIDEO volume %d\n", v);
		nf_debug(l);	/* (the rigs') */
	}
	else if (s == 0x01 || s == 0x61)		/* Esc, Undo: stop a video that is still coming */
		player_stop();
}

/* EVideo's own windows (the main one, the Performance window, the
   library's): the AES sends a window's messages to its program alone, so
   each a message comes for is ours. The video's colours stay while one of
   them is on top, and go back only when another program's comes up (a
   click on the Performance window gave them back, 7 Dec 2026) */
#define OURS_MAX 8
static short ours[OURS_MAX];
static int n_ours, untop_seen;

static int is_ours(short h)
{
	int i;
	if (h > 0 && h == wh)
		return 1;
	for (i = 0; i < n_ours; i++)
		if (ours[i] == h)
			return 1;
	return 0;
}

static void window_seen(const short *m)
{
	int i;
	if (m[0] < WM_REDRAW || m[0] > 40 || m[3] <= 0)
		return;
	for (i = 0; i < n_ours && ours[i] != m[3]; i++)
		;
	if (m[0] == WM_CLOSED) {
		if (i < n_ours)
			ours[i] = ours[--n_ours];	/* (closed: its handle may be another program's next) */
	} else if (i == n_ours && n_ours < OURS_MAX)
		ours[n_ours++] = m[3];
	if (m[0] == 30)		/* WM_UNTOPPED (AES 4): the top looked at after the turn's messages */
		untop_seen = 1;
	else if (m[0] == WM_TOPPED || m[0] == WM_NEWTOP || m[0] == 31)	/* (31: WM_ONTOP) */
		player_topped(1);
}

int ours_on_top(void)
{
	short t, d;
	return wind_get(0, WF_TOP, &t, &d, &d, &d) && is_ours(t);
}

/* after a turn's messages: the video's colours given back where the window
   on top now isn't one of EVideo's */
static void top_check(void)
{
	if (!untop_seen)
		return;
	untop_seen = 0;
	if (!ours_on_top())
		player_topped(0);
}

/* a video handed to EVideo (VA_START, or the command line it was started
   with: the desktop's way to open a file with it): an address played, a
   file opened (an MP4 Direct's, a saved video EVideo's own); "" alone tops
   the window */
static void open_handed(const char *s)
{
	char a[URL_MAX];
	/* (the words in order: --back=PATH kept for the way back, EWeb's Play
	   in EVideo, and any other option passed over; the first video played) */
	a[0] = 0;
	while ((s = av_arg(s, a, sizeof(a))) != 0 && back_arg(a))
		a[0] = 0;
	if (!s || !a[0]) {
		if (wh > 0)
			wind_set(wh, WF_TOP, wh, 0, 0, 0);
		return;
	}
	evlog("handed %s", !strncmp(a, "http", 4) ? "an address" : "a file");
	if (!strncmp(a, "http://", 7) || !strncmp(a, "https://", 8)) {
		prefs_set_last(a);
		player_play(a, 0);
	} else
		player_open_file(a);
}

static void on_message(short *m)
{
	const char *avs;
	window_seen(m);
	if (perf_message(m) || lib_message(m))
		return;		/* (the Performance window's own, the library's) */
	if (av_message(m, &avs) == AV_START) {
		open_handed(avs);
		return;
	}
	switch (m[0]) {
	case MN_SELECTED:
		do_cmd(mbar_command(&mb, m[4]));
		menu_tnormal(mb.tree, m[3], 1);
		break;
	case WM_REDRAW:
		if (m[3] == wh) {
			GRECT a;
			a.x = m[4], a.y = m[5], a.w = m[6], a.h = m[7];
			main_redraw(&a);
		}
		break;
	case WM_TOPPED:
	case WM_NEWTOP:
		if (m[3] == wh)
			wind_set(wh, WF_TOP, wh, 0, 0, 0);	/* (the colours: window_seen) */
		break;
	case WM_CLOSED:
		if (m[3] == wh)
			quit = 1;
		break;
	case WM_MOVED:
		if (m[3] == wh) {
			short x = m[4], y = m[5], ww, wwh, d;
			work_size(&ww, &wwh);
			place(&x, &y, ww, wwh);
			wind_set(wh, WF_CURRXYWH, x, y, m[6], m[7]);
			wind_get(wh, WF_CURRXYWH, &x, &y, &d, &d);
			prefs_set_window(x, y);
			layout();
			{
				char l[60];
				snprintf(l, sizeof(l), "EVIDEO window %d %d moved\n", x, y);
				nf_debug(l);
			}
		}
		break;
	case AP_TERM:
		quit = 1;
		break;
	}
}

/* one turn of events: the player's own between them (its frames, the
   network); 1 when an event came, whose turn it then is alone (a key's
   answer not held up by a frame: the guidelines' Speed) */
static int turn(unsigned long wait)
{
	short m[8];
	AEVENT e;
	unsigned long t = tos_ms();
	evnt_multi_(MU_KEYBD | MU_MESAG | MU_BUTTON | MU_TIMER, 1, 1, 1, wait, m, &e);
	if (tos_ms() - t > tm_evnt_mx)
		tm_evnt_mx = tos_ms() - t, tm_evnt_which = e.which, tm_evnt_msg = (e.which & MU_MESAG) ? m[0] : 0;
	if (e.which & MU_MESAG)
		on_message(m);
	if (e.which & MU_KEYBD)
		on_key(&e);
	if ((e.which & MU_BUTTON) && perf_button(&e, player_step, on_message))
		e.which &= ~MU_BUTTON;	/* (a click in the Performance window: the other view) */
	if ((e.which & MU_BUTTON) && lib_button(&e, player_step, on_message))
		e.which &= ~MU_BUTTON;	/* (a click in the library window) */
	if ((e.which & MU_BUTTON) && wh > 0 && wind_find(e.mx, e.my) == wh)
		strip_click(e.mx, e.my);
	return (e.which & (MU_KEYBD | MU_MESAG | MU_BUTTON)) != 0;
}

/* the window drawn again behind a dialog window (Settings, Open URL,
   About) as the AES asks, while the dialog waits: under a multitasking
   AES a dialog moved leaves the window to be drawn at once (guidelines
   3.5), not when the dialog closes */
static void redraw_under(const short *m)
{
	GRECT a;
	if (m[0] == WM_REDRAW && (perf_message((short *)m) || lib_message((short *)m)))
		return;
	if (m[0] != WM_REDRAW || m[3] != wh)
		return;
	a.x = m[4], a.y = m[5], a.w = m[6], a.h = m[7];
	main_redraw(&a);
}

/* a crash: the screen's colours given back before EVideo goes (the
   video's pens, the strip's in true colour: guidelines 5.2) */
static void crash_quit(const char *what)
{
	(void)what;
	player_topped(0);
	strip_exit();
}

/* a call that waits (connecting) keeps the window drawn */
void ev_idle(void)
{
	busy_idle();
}

/* the first code is common's cpucheck (cpucheck_cf.S in the FireBee's
   build): the 68000 build runs on every machine, the FireBee's own one
   says on any other which package to take (the guidelines, 7.4) */
#ifdef __mcoldfire__
const char cpu_alert[] = "[3][This evideo.prg is for the|FireBee. On an ST, STE, TT or|Falcon, install EVideo's|standard package.][ Quit ]";
#else
const long cpu_need = 0;
const char cpu_alert[] = "[3][EVideo can't run here.][ Quit ]";
#endif
int app_main(void);
int app_main(void)
{
	short work_out[57], d;
	ap_id = appl_init();
	if (ap_id < 0)
		return 1;
	prefs_read();
	vdi_h = graf_handle(&gl_wchar, &gl_hchar, &d, &d);
	cw = gl_wchar;
	ch = gl_hchar;
	vdi_h = v_opnvwk_(vdi_h, work_out);
	if (vdi_h <= 0) {
		form_alert(1, "[3][EVideo can't open its screen:|the VDI has no memory for it.][ Quit ]");
		appl_exit();
		return 1;
	}
	scr_w = work_out[0] + 1;
	scr_h = work_out[1] + 1;
	player_pixel(work_out[3], work_out[4]);
	vq_extnd(vdi_h, 1, work_out);
	planes = work_out[4];
	if (!screen_check("EVideo", scr_w)) {
		v_clsvwk(vdi_h);
		appl_exit();
		return 1;
	}
	key_state_init();
	vst_alignment(vdi_h, 0, 5);
	text_font(vdi_h, 1, cw, ch);
	crash_install(app_dir(), "EVideo", app_version);
	term_install();		/* (the sound and its tick put away however EVideo ends: common's term.c) */
	crash_cleanup = crash_quit;
	dlg_redraw_hook = redraw_under;
	wind_get(0, WF_WORKXYWH, &desk_x, &desk_y, &desk_w, &desk_h);
	pf_idle = ev_idle;
	if (mbar_build(&mb, bar, gl_wchar, gl_hchar, scr_w, scr_h)) {
		form_alert(1, "[3][EVideo: not enough memory.][ Quit ]");
		v_clsvwk(vdi_h);
		appl_exit();
		return 1;
	}
	menu_icheck(mb.tree, mbar_object(&mb, C_LOG), prefs_log());
	evlog_switch(prefs_log());
	evlog("the screen %d x %d, %d planes; the Gateway %s, port %d", scr_w, scr_h, planes,
	      prefs_gate()[0] ? prefs_gate() : "(none set)", (int)prefs_port());
	menu_bar(mb.tree, 1);
	graf_mouse(ARROW, 0);
	help_init();
	player_init();
	strip_init();
	open_window();
	crash_offer("EVideo", "in EVideo's folder");
	if (prefs_loadwindow_open())
		perf_open();	/* (open at the end before: where it was) */
	lib_init();		/* (its window too, open at the end before) */
	av_init("EVIDEO");	/* (VA_START: the desktop hands EVideo a video, guidelines 4.1) */
	av_window(wh, 1);
#ifdef AES_PROFILE
	{
		/* (the profiled build: where TOS put the text, for tests/hatari/gemprof.py's
		   breaks and names: the PRG carries no symbols) */
		extern void player_step(void);
		char l[48];
		snprintf(l, sizeof(l), "EVIDEO text at %lx\n", (unsigned long)player_step);
		nf_debug(l);
	}
#endif
	nf_debug("EVIDEO ready\n");
	if (av_command()[0])
		open_handed(av_command());	/* (started with a video: a file dropped on it) */
	while (!quit) {
		menus();
		/* (the Performance window's look, once a second: a turn of its own) */
		top_check();
		/* (the library window open: its turns every 20 ms, not each
		   second, and between the Performance window's, which took
		   every one of a second's: its rows never came, 0.6) */
		unsigned long w = player_wait(), t0 = tos_ms(), t1, t2;
		int on;
		if (lib_is_open() && w > 20 && player_state() != PS_PLAYING && player_state() != PS_WAITING)
			w = 20;		/* (the library's turns, not while a video plays: lib_step) */
		on = turn(w);
		t1 = tos_ms();
		TM_ADD(TM_GEM, t1 - t0);
		if (!on && !(player_quiet() && perf_step())) {
			lib_step();	/* (the library's rows it waits for, then a picture) */
			t2 = tos_ms();
			player_step();
			if (tos_ms() - t2 > tm_mx[TM_N])
				tm_mx[TM_N] = tos_ms() - t2;
		} else
			t2 = tos_ms();
		TM_ADD(TM_WINDOWS, t2 - t1);
		if (tos_ms() - t0 > tm_turn_max)
			tm_turn_max = tos_ms() - t0;
	}
	av_window(wh, 0);
	av_exit();
	perf_quitting();
	lib_quitting();
	player_stop();
	player_exit();
	evlog("quit");
	evlog_save();
	strip_exit();
	prefs_flush();
	if (wh > 0) {
		wind_close(wh);
		wind_delete(wh);
	}
	menu_bar(mb.tree, 0);
	mbar_free(&mb);
	v_clsvwk(vdi_h);
	nf_debug("EVIDEO done\n");
	if (back_quit())
		nf_debug("EVIDEO back\n");	/* (the program that started EVideo, again with --resume) */
	appl_exit();
	return 0;
}
