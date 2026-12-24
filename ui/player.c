/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * player.c - a video through the Gateway (docs/DESIGN.md 3, 4).
 *
 * The request goes to videogate as one HTTP/1.0 GET; what comes back is
 * read without waiting (net_read) into a ring at every turn of events,
 * the packets taken out of it whole (avs.c checks each before it is
 * used) and kept in memory (vidcache.c, its time made the video's own),
 * and each frame played from there at its time: always to the picture kept
 * off the screen (in the screen's own format, so a redraw is one copy and
 * never asks the Gateway again), and straight into the screen as well
 * when the window is on top with the picture whole (common's vid_frame and vid_frame6:
 * the copy alone). The clock is the 200 Hz one until the sound comes
 * (0.3).
 *
 * A jump to a place still in memory plays from there at once: the
 * picture kept last before it, and the frames after it applied unseen up
 * to the place (decided 6 Dec 2026, DESIGN.md 4); elsewhere a new
 * request, the picture on the screen until the new one comes.
 *
 * Colours: on 256 colours the picture takes the family's picture pens
 * 192-255 while its window is on top (picpens.c, guidelines 5.2); on 16
 * and 4, the screen's pens when "The video's own colours" is ticked
 * (decided 6 Dec 2026), else the Gateway is sent the screen's colours
 * and dithers to them. Given back the moment the window isn't on top.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ui.h"
#include "plat.h"
#include "util.h"
#include "alert.h"
#include "busy.h"
#include "picpens.h"
#include "vidcopy.h"
#include "avs.h"
#include "player.h"
#include "strip.h"
#include "prefs.h"
#include "urldlg.h"
#include "bgwork.h"
#include "evlog.h"
#include "vidcache.h"
#include "autofit.h"
#include "charset.h"
#include "bigbuf.h"
#include "vsound.h"
#include "vlib.h"
#include "direct.h"
#include "tcyuv.h"
#include "tcyuv8.h"
#include "resamp.h"
#include "hwpal.h"
#include "netudp.h"
#include "udpring.h"

#define Logbase() ((unsigned char *)trap14_w(3))
#define RING_MIN (96L << 10)
#define RING_MAX (512L << 10)
#define PIC_DEFAULT_W 320
#define PIC_DEFAULT_H 200

extern int conn_stop;

static int state = PS_IDLE;
static int fmt;				/* the screen's format (AVS_*): 0 none EVideo plays on */
static short gbs, shift;		/* a screen group's bytes, and their log2 */
static short pix_w = 1, pix_h = 1;	/* the screen's pixel, its width over its height */
static GRECT area, pic;			/* the picture's area in the window, the picture in it */

static unsigned char *ring;
static int ring_big;			/* the ring from GEMDOS (big_alloc), not the heap */
static long cap, rd, wr;
static int sock = -1, got_header;
static char url[URL_MAX];
static unsigned long at_ms;		/* where this request started in the video */
static unsigned long total_ms;		/* the video's length, known since its first head (0 unknown, live) */

static AVS_HEAD head;
static int have_head;
/* the stream coming in: its head (head's, or a join's new one) and the
   join: 1 asked (the new stream's head and palette go into memory as
   markers, played when reached), 2 those markers in memory (join_apply) */
static AVS_HEAD rx_head;
static int joining;
static unsigned long join_at;		/* where the joined stream starts, the video's ms */
static int play_size, play_fps;		/* the size and rate playing (SIZE's and FPS's numbers; 0 a file) */
static int rq_size, rq_fps;		/* the last asked for */
static unsigned char *off;		/* the picture off the screen, the screen's format */
/* the codebook (Q frames, vq=1; decided 12 Dec 2026, docs/FRAMESTUDY.md):
   its AVS_BOOK groups of the screen's bytes, and whether the frame being
   applied is one of its */
static unsigned char *book;
static short book_gbs;
static int qf;
/* the tiles' frames (T, tiles=1; decided 24 Dec 2026, DESIGN.md 3.2): 2048 tiles of 8 rows of one byte a plane, and
   whether the frame being applied is one */
static unsigned char *tbook;
static short tbook_bytes;
static int tf;
static int t_seen;
static int q_seen;			/* this stream's Q frames said in the log */
static int vq_format(void);
static int tile_format(void);
static int tile_book(void);
static long off_stride;
static unsigned long base, last_pts, paused_at, last_turn, last_second;
static int any_frame, ended;
static long n_shown, n_late;		/* (the rigs: frames shown, and shown later than a frame's time) */
/* the Performance window's counts, never set back (player_load takes their
   change between its looks): frames shown, late, bytes come, and the time
   the work took, ms: the reads that brought bytes, the packets taken into
   memory, the frames drawn, the second's line (a read that found nothing
   isn't counted: while the stream comes the turns follow each other with
   no wait, and the processor would read as always full) */
static unsigned long c_shown, c_late, c_bytes, c_busy;
unsigned long tm[TM_N], tm_mx[TM_N + 1], tm_turn_max, tm_evnt_mx;
short tm_evnt_which, tm_evnt_msg;
static unsigned long read_cheap = 5;	/* READ_CHEAP: 5 ms, 15 on a 68020 or better (player_init) */
static unsigned long n_reads;		/* the network reads of the last 10 s, for the log */
/* a pause after which the Gateway's connection is taken as gone: its
   PAUSE_MAX is 600 s, a little before it */
#define PAUSE_DROPPED 570000UL
static int after_frame;			/* a frame shown this turn: the Performance window's turn next */
static unsigned long rd_last, rd_gap;	/* the last read of the network, the longest gap since the last look */
/* the log's line each 10 s while it plays: its own counts (the Performance
   window's are reset by its looks) */
static unsigned long lg_at, lg_bytes, lg_shown, lg_late, lg_gap;
static long rate_most;			/* the most come a second, this stream */
static unsigned long c_var;		/* of c_busy, the part that grows with the picture: frames, reads, taking */
/* Auto (auto_decide): its size and rate now (SIZE's and FPS's numbers) and what it measures */
static int a_size, a_fps;
#define AUTO_WARM 3
#define AUTO_SECS 6
static int a_secs;			/* seconds of this stream played, measuring */
static int a_settled;			/* this video's best reached: no more steps */
static long a_ceiling;			/* a step's cost too much in this video (autofit.h) */
static int a_go;			/* the change to make, the next turn */
static unsigned long a_t, a_busy, a_var, a_shown, a_late, a_bytes;
static unsigned long a_link, a_lbytes, a_lat;	/* the fastest KB a second the network brought this video (0.14) */
static long a_under;			/* the sound's underruns at the start */
static unsigned long a_refill;		/* the holds for the network at the start */
static unsigned long a_wait0;		/* Auto waiting for the Gateway's lead to be here: since */
static unsigned long a_again;		/* a "stays": measured again from (tos_ms), 0 now */
static unsigned long clock_ms(unsigned long now);
static long asked_sig = -1;		/* Settings as the stream was asked with (settings_sig) */
static long settings_sig(void);

static long ahead_ms = 2000;		/* the video the Gateway sends ahead of its clock (videogate's ahead=) */
/* the sound's own place in memory, ahead of the frames': the next packet
   to look at, and the bytes of an 'A' packet already in the ring */
static long snd_pos, snd_off;
static unsigned long rx_snd_ms;	/* the last sound packet come, its time (VC_NONE: none) */
static int snd_tail;			/* all of the sound written: the 200 Hz clock to the end */
static int snd_tried;			/* the sound's ring opened (or not) for this start or jump */
static unsigned long snd_fed;		/* when the sound was last fed (each 40 ms at most) */
static int snd_dead;			/* the DMA's place stood with sound written: not opened again */
static int rep_done;			/* a library video's place told to its server (vlib.c) */

/* a library video ("jellyfin:<id>") left: where it stopped, or that it
   ended, told to Jellyfin once (a jump in it is no leaving) */
static void report_place(int to_end)
{
	char id[ML_ID];
	if (rep_done || !have_head || !lib_line(url, id))
		return;
	rep_done = 1;
	lib_report(url, last_pts, to_end);
}

static long play_pos;			/* the next packet to play, in the memory (vidcache) */
static int fh = -1;			/* a file opened (File > Open...): read as the network would be */
static char file_name[80];		/* its name, for the log and the title */
static unsigned char head_pkt[8 + AVS_HEAD_MIN + AVS_TITLE_MAX + 2], pal_pkt[8 + 4 + 256 * 3];
/* a palette for each scene (videogate 1.11): the stream's first P is applied as it comes (pal0: what a jump to
   the start and a saved file begin with); the later ones wait in memory as markers and are applied where played.
   tpal: the last taken, kept with the pictures of a saved file's K packets */
static unsigned char pal0_pkt[8 + 4 + 256 * 3], tpal_pkt[8 + 4 + 256 * 3];
static long pal0_len, tpal_len;
static int pal_taken;
static void got_palette(const AVS_PKT *p);
static long head_len, pal_len;		/* the stream's head and palette as they came: a file saved starts with them */
static int seeking;			/* a jump in memory: frames applied unseen up to seek_to */
/* the network fallen behind (decided 9 Dec 2026): the video kept ahead of
   the clock under REFILL_LOW while the stream still comes, the clock and the
   sound held until REFILL_HIGH is here (or all of it), so that the sound
   never runs dry a few ms at a time, heard as crackle and buzz */
#define REFILL_LOW 400
#define REFILL_HIGH 2000
static int refill;
static unsigned long refill_at, refill_clock, n_refill;
static long refill_under;		/* the sound's underruns at a hold's start (2: its silence one of them) */
static int refill_say;			/* the info line to change, in a turn of its own: 1 held, 2 on */
static unsigned long seek_to;
#define NO_MEMORY "There isn't enough memory to play the video."
static long budget;			/* the memory's share for the video kept (vidcache) */

/* Direct (direct.c: VDEC.OVL): the video decoded here, a true-colour
   screen's form (tcyuv) */
static int direct;			/* the video playing is Direct's */
static char dsrc[URL_MAX];		/* its file or address */
static TC_FORM tcf;
static int tc_ok;			/* the screen is true colour: tcf says its form */
/* the Gateway's 16-bit picture (tc16, the Falcon's 5-6-5) on a screen of
   another form: a graphics card's 15, 24 or 32 bits, or its 16 the other way
   round (decided 9 Dec 2026). off keeps the stream's own form, as a jump, a
   picture kept and a saved file want it; dpic the screen's, made from it
   (common's tcpix.c) for each frame's changed groups, and whole where off
   was changed whole (deep_dirty) */
static int deep;
static unsigned char *dpic;
static long dpic_stride;
static int deep_dirty;
static TC_YUV *tyuv;
static TC_YUV8 *t8;			/* a 256-colour screen's: the family's picture pens (tcyuv8) */
static uint8_t *d_row;			/* (f6: a row's pens before tc8_planes makes them planes) */
static int d_bpp;			/* the picture kept off the screen: its bytes a pixel (8 bits: 1) */
#define DV_SCREEN (tc_ok || PENS8 || fmt == AVS_F8)	/* a screen Direct plays on: true colour, or 256 colours */
static VDEC_INFO dinfo;
static int d_pic;			/* a picture in off, waiting for its time */
static unsigned long d_pic_ms;
static int d_end;			/* the pictures' decoder has given all */
static int d_snd_end;			/* the sound's has */
static unsigned long d_snd_to;		/* where the sound decoded so far ends, the video's ms */
static unsigned long d_shown_at;	/* when the last picture was shown (tos_ms) */
static unsigned long d_t_pic, d_t_make, d_t_snd, d_n_dec;
static long d_s_shown, d_s_late;		/* (the counts at the last second's line) */	/* (the rigs: each second's time decoding, making, the sound's) */
static int d_snd;			/* the sound wanted: opened with its first piece */
static long d_rate;			/* the DMA's rate for it */
static RESAMP d_rs;
static short *d_pcm;			/* sound resampled, waiting for room in the ring */
static long d_pcm_cap, d_pcm_n, d_pcm_at;
static unsigned long d_from;		/* a start's or a jump's place: what is before it is passed over */
static int dv_start(const char *src, unsigned long from);
static int dv_jump(unsigned long ms);
static void dv_step(void);
static void dv_stop(void);

static short pal_n, pal_first, pal_rgb[256][3];	/* the stream's palette (VDI's 0-1000) */
/* the family's picture pens, 192-255: f6 and c8, the Gateway's and Direct's */
#define PENS8 (fmt == AVS_F6 || fmt == AVS_C8)
/* the registers 16-254 the picture's, the Gateway's (its 239 colours) and Direct's (a cube
   of 216 in 16-231), the hardware's while EVideo is on top (f8, decided 10 Dec 2026: the
   video in all its colours, from the Gateway and from a file alike) */
#define FULL8 (fmt == AVS_F8)
static int pal_held;
static short saved16[16][3];
static long saved256[256], set256[256];	/* (0x00RRGGBB: the registers as they were, the video's) */
static short held256, held_first;			/* the registers saved (the palette may change before they go back) */

/* ---- the screen ---- */

/* the screen's bytes a line (Line-A's BYTES_LIN), once; 0 on a FireBee,
   where 0xa000 is the ColdFire's EMAC (macw: four bytes that swallow the
   next instruction's word), never Line-A, in a ColdFire build and in a
   68000 program alike (the _CF_ cookie): the frames then go through the
   VDI's copy (common's aboutbox.c, EWeb's FireBee fault of 19 Nov 2026) */
static long bytes_line(void)
{
	static long bpl = -1;
	if (bpl < 0) {
#ifdef __mcoldfire__
		bpl = 0;
#else
		if (get_cookie(0x5F43465FL)) {	/* '_CF_' */
			bpl = 0;
		} else {
			register const short *a0 __asm__("a0");
			__asm__ volatile(".dc.w 0xa000" : "=r"(a0) : : "d0", "d1", "d2", "a1", "a2", "memory", "cc");
			bpl = a0[-1];		/* BYTES_LIN */
			/* (Line-A the screen the VDI draws on: its planes the same,
			   its line wide enough for it. Not so under fVDI on a
			   graphics card, whose Line-A is the ST's screen's: frames
			   written by Logbase went to a screen not shown, 9 Dec
			   2026; there through the VDI alone) */
			if (a0[0] != planes || bpl < (long)scr_w * (planes == 15 ? 16 : planes) / 8)
				bpl = 0;
		}
#endif
	}
	return bpl;
}

void player_pixel(short w_um, short h_um)
{
	pix_w = w_um > 0 ? w_um : 1;
	pix_h = h_um > 0 ? h_um : 1;
}

static long off_need;			/* the picture's buffer: its bytes, size */
static int off_w, off_h;
static int fresh;			/* the stream's first frame not shown yet */
/* (the family's slice less a step of the 200 Hz clock the time is
   measured by: a turn that reads 35 ms may be nearly 40, and with the
   sound on time a stock Falcon's turns came to 55 ms against the
   guidelines' 50) */
static unsigned long turn_ms = BG_SLICE_000 - 5;	/* (see TURN_MS) */
#define TURN_MS turn_ms

/* the video's memory: a chunk of TT RAM where there is some, else ST
   RAM (common's bigbuf), all of it or none */
static void *cache_alloc(long n)
{
	long got;
	int tt;
	void *p = big_alloc(n, &got, &tt);
	if (p && got < n) {
		big_free(p);
		return 0;
	}
	if (p && tt)
		vc_set_tt(1);
	return p;
}

void player_init(void)
{
	long free_ = (long)Malloc(-1L);
	if (get_cookie(0x5F435055L) >= 20) {	/* '_CPU' */
		turn_ms = BG_SLICE_030 - 5;
		/* (the reads between a turn's parts: on a 68020 or better where a read costs up to 15 ms, as a
		   real card's does through STinG, not 5: a read each turn only held STinG's window of 4380 bytes
		   to 55 KB/s on a Falcon, 1.0) */
		read_cheap = 15;
	}
	switch (planes) {
	case 1: fmt = AVS_MONO; gbs = 2; shift = 1; break;
	case 2: fmt = AVS_ST2; gbs = 4; shift = 2; break;
	case 4: fmt = AVS_ST4; gbs = 8; shift = 3; break;
	/* (8: the Falcon's or the TT's planes, f8 with the whole palette where its
	   registers are the XBIOS's; else f6 in the picture pens. c8 below: a
	   card's packed pixels) */
	case 8: fmt = hwpal_kind() ? AVS_F8 : AVS_F6; gbs = 16; shift = 4; break;
	case 16: fmt = AVS_TC16; gbs = 32; shift = 5; break;
	default: fmt = 0; break;
	}
	if (planes == 8) {
		/* a graphics card's 256 colours, a byte a pixel (vq_scrninfo's
		   word 0: 2, packed pixels): c8, the same pens as f6, 16 bytes
		   a group of 16 (DESIGN.md 3.3); else the Falcon's planes, f6 */
		static short info[272];
		if (vq_scrninfo(vdi_h, info) && info[0] == 2)
			fmt = AVS_C8;
	}
	if (planes >= 15) {
		/* (the form from the VDI where it says it, else tcpix's Falcon) */
		static short info[272];
		tc_ok = tc_form(&tcf, planes, vq_scrninfo(vdi_h, info) ? info : 0);
		if (tc_ok && !(planes == 16 && tcf.same && !tcf.intel)) {
			deep = 1;	/* (tc16 asked for, widened here) */
			fmt = AVS_TC16;
			gbs = 32;
			shift = 5;
		}
	}
	cap = free_ / 4;
	if (cap > RING_MAX)
		cap = RING_MAX;
	if (cap < RING_MIN)
		cap = RING_MIN;
	/* (straight from GEMDOS: through malloc, a 1 MB ST's heap took a block
	   of 256 KB for it, and the video kept had none left) */
	{
		long got;
		int tt;
		ring = big_alloc(cap, &got, &tt);
		if (ring && got < cap) {
			big_free(ring);
			ring = 0;
		}
		ring_big = ring != 0;
		if (!ring)
			ring = malloc((size_t)cap);
	}
	if (!ring)
		cap = 0;
	/* the video kept: half the TT RAM where there is a megabyte of it,
	   else a third of the ST RAM left; never under two chunks (a frame's
	   whole picture fits in one) */
	{
		long tfree = (long)Mxalloc(-1L, 1), sfree = (long)Malloc(-1L);
		if (tfree == -32 || tfree < 0)
			tfree = 0;	/* (TOS 1: no Mxalloc, no TT RAM) */
		budget = tfree >= (1L << 20) ? tfree / 2 : sfree / 3;
		if (budget > (long)VC_CHUNKS * VC_CHUNK)
			budget = (long)VC_CHUNKS * VC_CHUNK;
		if (budget < 2 * VC_CHUNK)
			budget = 2 * VC_CHUNK;
	}
	vc_setup(cache_alloc, big_free);
	prefs_auto(&a_size, &a_fps);
	if (!a_size) {
		a_size = fmt == AVS_MONO ? 3 : 1;	/* (nothing measured yet: 320x200 in mono, 160x96 in colour, 12.5) */
		a_fps = 3;
	}
	vs_setup();
	vs_volume(prefs_volume());
}

void player_exit(void)
{
	vs_exit();
	if (pal_held)
		player_topped(0);
	vc_free();
	if (ring_big)
		big_free(ring);
	else
		free(ring);
	ring = 0;
}

int player_state(void)
{
	return state;
}

unsigned long player_pos_ms(void)
{
	return last_pts;		/* (the video's own time: at_ms, then the frame shown) */
}

const char *player_title(void)
{
	return have_head ? head.title : "";
}

unsigned long player_len_ms(void)
{
	return total_ms;
}

/* the picture's area: the picture's size, or the default before one */
void player_size(short *w, short *h)
{
	if (have_head) {
		*w = (short)head.w;
		*h = (short)head.h;
	} else {
		/* (pixels half as wide, ST medium's: twice as many across) */
		*w = (short)(pix_w * 2 <= pix_h ? 2 * PIC_DEFAULT_W : PIC_DEFAULT_W);
		*h = PIC_DEFAULT_H;
	}
}

void player_layout(const GRECT *r)
{
	area = *r;
	pic.w = have_head ? (short)head.w : 0;
	pic.h = have_head ? (short)head.h : 0;
	pic.x = (short)(area.x + (((area.w - pic.w) / 2) & ~15));
	pic.y = area.y;
}

/* ---- drawing ---- */

static const short inv4[16] = { 0, 2, 3, 6, 4, 7, 5, 8, 9, 10, 11, 14, 12, 15, 13, 1 };	/* hardware -> VDI pen */
static const short inv2[4] = { 0, 2, 3, 1 };

static short pen_of(int hw)
{
	return planes == 4 ? inv4[hw & 15] : planes == 2 ? inv2[hw & 3] : (short)hw;
}



/* off made the screen's form whole, where it changed whole */
static void deep_whole(void)
{
	long y;
	if (!deep_dirty || !dpic || !off)
		return;
	for (y = 0; y < (long)head.h; y++)
		tc_row(&tcf, (const uint16_t *)(off + y * off_stride), dpic + y * dpic_stride, (long)head.w);
	deep_dirty = 0;
}

static void copy_rect(const GRECT *c)
{
	MFDB src, dst;
	short pxy[8];
	GRECT r = pic;
	if (!off || !rc_intersect(c, &r))
		return;
	memset(&src, 0, sizeof(src));
	memset(&dst, 0, sizeof(dst));
	if (deep && !direct) {
		deep_whole();
		src.fd_addr = dpic;
	} else
		src.fd_addr = off;
	src.fd_w = (short)head.w;
	src.fd_h = (short)head.h;
	src.fd_wdwidth = (short)(head.w / 16);
	src.fd_stand = 0;
	src.fd_nplanes = planes;
	pxy[0] = r.x - pic.x;
	pxy[1] = r.y - pic.y;
	pxy[2] = pxy[0] + r.w - 1;
	pxy[3] = pxy[1] + r.h - 1;
	pxy[4] = r.x;
	pxy[5] = r.y;
	pxy[6] = r.x + r.w - 1;
	pxy[7] = r.y + r.h - 1;
	vro_cpyfm(vdi_h, 3, pxy, &src, &dst);
}

/* the pen around the picture: black, or the video's darkest where it holds the screen's 16 or 4 */
static short dark_pen(void)
{
	int i, best = 0;
	long bv = 1L << 30;
	if (!pal_held || PENS8 || FULL8)
		return 1;	/* (f8: VDI pen 1 the register 255, the palette's black) */
	for (i = 0; i < pal_n && i < 16; i++) {
		long v = (long)pal_rgb[i][0] + pal_rgb[i][1] + pal_rgb[i][2];
		if (v < bv)
			bv = v, best = i;
	}
	return pen_of(best);
}

void player_draw(const GRECT *clip)
{
	GRECT c = *clip, a = area;
	if (!rc_intersect(&area, &c))
		return;
	(void)a;
	if (!off) {
		GRECT g = c;
		fill(&g, 1);
		return;
	}
	/* the area around the picture black, the picture copied */
	{
		GRECT s[4];
		int i;
		s[0] = area, s[0].h = (short)(pic.y - area.y);
		s[1] = area, s[1].y = (short)(pic.y + pic.h), s[1].h = (short)(area.y + area.h - s[1].y);
		s[2] = pic, s[2].x = area.x, s[2].w = (short)(pic.x - area.x);
		s[3] = pic, s[3].x = (short)(pic.x + pic.w), s[3].w = (short)(area.x + area.w - s[3].x);
		for (i = 0; i < 4; i++) {
			GRECT k = c;
			if (s[i].w > 0 && s[i].h > 0 && rc_intersect(&s[i], &k))
				fill(&k, dark_pen());
		}
	}
	copy_rect(&c);
}

/* ---- colours ---- */

/* the stream's colours on the screen (the window on top), or the screen's back */
void player_topped(int on)
{
	int i, was = pal_held;
	if (on && pal_n && !pal_held) {
		if (FULL8) {
			for (i = 0; i < pal_n; i++)
				set256[i] = (long)(pal_rgb[i][0] * 255L / 1000) << 16 | (long)(pal_rgb[i][1] * 255L / 1000) << 8 |
					    pal_rgb[i][2] * 255L / 1000;
			/* (from the palette's first: 16 from a Gateway that leaves
			   0-15 and 255 to GEM, 0 from one before it) */
			held256 = pal_n;
			held_first = pal_first;
			pal_held = hwpal_get(held_first, held256, saved256) && hwpal_set(held_first, held256, set256) ? 2 : 0;
		} else if (PENS8) {
			pal_held = picpens_take(vdi_h, pal_n, (const short (*)[3])pal_rgb) ? 3 : 0;
		} else if ((fmt == AVS_ST4 || fmt == AVS_ST2) && prefs_own_colours()) {
			for (i = 0; i < pal_n && i < 16; i++) {
				vq_color(vdi_h, pen_of(i), saved16[i]);
				vs_color(vdi_h, pen_of(i), pal_rgb[i]);
			}
			pal_held = 1;
		}
	} else if (!on && pal_held) {
		if (pal_held == 2) {	/* (as it was taken: Direct may have started since) */
			hwpal_set(held_first, held256, saved256);
			if (nf_on) {
				/* (the rigs': the registers read back, as they were before) */
				hwpal_get(held_first, held256, set256);
				nf_debug(memcmp(set256, saved256, (size_t)held256 * sizeof(long)) ?
					 "EVIDEO registers not as they were\n" : "EVIDEO registers as they were\n");
			}
		}
		else if (pal_held == 3)
			picpens_give(vdi_h);
		else
			for (i = 0; i < pal_n && i < 16; i++)
				vs_color(vdi_h, pen_of(i), saved16[i]);
		pal_held = 0;
	}
	if (pal_held != was) {
		lib_palette();	/* (the library window's pictures to the pens as they are now) */
		nf_debug(pal_held ? "EVIDEO colours held\n" : "EVIDEO colours given\n");
	}
}

static void feed_sound(void);

/* while the library window's requests wait (libgem's feed): the sound fed
   from memory, nothing else (no network read, no alert, no drawing) */
void player_feed(void)
{
	vs_poll();
	if (vs_on() && state == PS_PLAYING)
		feed_sound();
}

/* ---- the request ---- */

static void say(const char *what)
{
	char l[120];
	snprintf(l, sizeof(l), "EVIDEO %s\n", what);
	nf_debug(l);
	evlog("%s", what);
}

/* ---- the stream by UDP (docs/UDP.md, videogate 1.5): datagrams put back
   in order (udpring.c) into the ring as the TCP stream's bytes would come;
   the TCP connection kept for the session, the Atari's lines on it (R the
   report each second, N a gap asked again, P and G the pause, T the rest
   over TCP). An older Gateway answers without a token: TCP as ever */
#define UDP_WINDOW 65536L		/* the bytes held past a gap */
static int udp = -1;			/* the endpoint, -1 none */
static int udp_on;			/* the stream comes by UDP */
static int udp_was;			/* (this stream's: by UDP at its start, for the footer) */
static unsigned long udp_token;
static UDPR ur;
static unsigned char *ur_mem;
static unsigned char u_dg[1500];
static int u_any;			/* a datagram of this session has come */
static int u_bad5;			/* the 5 s spells running that lost more than a tenth */
static int u_spoilt;			/* this spell not judged: the start, a pause, a turn of 0.5 s or more */
static unsigned long u_tick;		/* the last udp_tick */
static unsigned long u_fill;		/* how long a gap asked for took to fill lately, ms */
static unsigned long u_first;		/* when the gap was first asked for */
static unsigned long u_endchk;		/* when the TCP connection's end was last looked for */
static unsigned long u_ask_wait;	/* the wait before a gap is asked for again, ms */
static unsigned long u_since, u_report, u_gap_at, u_gap_off, u_asked_at, u_check;
static unsigned long u_got, u_asks, u_n, u_all_asks, u_bad, u_c_got, u_c_asks;

static void udp_close(void)
{
	if (udp >= 0)
		net_udp_close(udp);
	udp = -1;
	udp_on = 0;
}

static void udp_say(const char *l)
{
	if (sock >= 0)
		net_write(sock, l, (long)strlen(l));
}

static void udp_fallback(const char *why)
{
	char l[32];
	evlog("UDP: %s: on over TCP from byte %lu", why, ur.next);
	snprintf(l, sizeof(l), "T %lu\n", ur.next);
	udp_say(l);
	udp_close();
}

/* the datagrams come, put in order; what follows in order into the ring:
   its bytes. Up to 32, while the call stays within UDP_CHEAP ms: a stack
   that does its work in the call (the rigs' FAKESTNG, through a serial
   line) gave turns of 1.4 s with 32 at a time (the speed rig, 13 Dec 2026) */
#define UDP_CHEAP 20		/* (0.13's 5, the stand-in's: an Atari with STinG read 20 KB/s, every
				   datagram come and waiting, decided 13 Dec 2026) */
static long udp_once(void)
{
	long k, took = 0;
	int i;
	unsigned long t0 = tos_ms();
	for (i = 0; i < 32; i++) {
		unsigned long tok, off;
		unsigned n;
		if (i && tos_ms() - t0 >= UDP_CHEAP)
			break;
		unsigned char *d = u_dg, keep[12];
		/* (in order, nothing held past a gap, room for a whole one: STinG's
		   copy straight into the ring, its 12-byte head over the ring's last
		   12 bytes, kept and put back: no copy of EVideo's at all) */
		int in = !ur.np && wr + took >= 12 && cap - wr - took >= (long)sizeof(u_dg) - 12;
		if (in) {
			d = ring + wr + took - 12;
			memcpy(keep, d, 12);
		}
		k = net_udp_recv(udp, d, sizeof(u_dg));
		if (k <= 0) {
			if (in)
				memcpy(d, keep, 12);
			break;
		}
		tok = (unsigned long)d[0] << 24 | (unsigned long)d[1] << 16 | (unsigned long)d[2] << 8 | d[3];
		off = (unsigned long)d[4] << 24 | (unsigned long)d[5] << 16 | (unsigned long)d[6] << 8 | d[7];
		n = (unsigned)d[10] << 8 | d[11];
		if (k < 12 || tok != udp_token || (long)n != k - 12) {
			if (in)
				memcpy(d, keep, 12);
			u_bad++;
			continue;
		}
		u_got++, u_n++, u_c_got++;
		u_any = 1;
		if (in && off == ur.next) {
			memcpy(d, keep, 12);	/* (its bytes are in place after them) */
			took += (long)n;
			ur.next += n;
			continue;
		}
		if (in) {
			/* (out of order: to the window, from a copy, and the ring's bytes put back) */
			memcpy(u_dg, d, (size_t)k);
			memcpy(d, keep, 12);
			d = u_dg;
		} else if (off == ur.next && !ur.np && (long)n <= cap - wr - took) {
			memcpy(ring + wr + took, d + 12, n);
			took += (long)n;
			ur.next += n;
			continue;
		}
		if (took) {
			/* (the rest through the window, after what went straight in) */
			wr += took, c_bytes += (unsigned long)took;
			took = 0;
		}
		ur_put(&ur, off, d + 12, (long)n);
	}
	if (took)
		return took;
	return ur_take(&ur, ring + wr, cap - wr);
}

/* each turn while the stream comes by UDP: the gaps asked for, the report,
   the TCP connection's end, the fallbacks */
static void udp_tick(unsigned long now)
{
	char l[64], t[16];
	unsigned long off;
	long g, r;
	if (!u_any && now - u_since > 2000) {
		udp_fallback("nothing came in 2 s");
		return;
	}
	g = ur_gap(&ur, &off);
	/* (a gap asked for and filled: how long that took, the asks again waiting
	   twice that; the stand-in's stack held 0.8 s of datagrams, and asks again
	   after 200 ms made most of what the Gateway sent resends, 13 Dec 2026) */
	if (u_gap_at && u_asked_at && (g <= 0 || off != u_gap_off)) {
		unsigned long f = now - u_first;
		u_fill = u_fill ? (u_fill * 3 + f) / 4 : f;
		if (u_fill > 2000)
			u_fill = 2000;
	}
	if (g > 0) {
		if (!u_gap_at || off != u_gap_off)
			u_gap_at = now, u_gap_off = off, u_asked_at = 0,
			u_ask_wait = u_fill * 2 > 200 ? u_fill * 2 : 200;
		/* (a gap asked for once counts as a loss; asked again, it waits twice
		   as long each time, up to 2 s: a slow link's answers on their way,
		   the asks again counted as losses, slowed the Gateway to nothing) */
		if (now - u_gap_at >= 30 && (!u_asked_at || now - u_asked_at >= u_ask_wait)) {
			snprintf(l, sizeof(l), "N %lu %ld\n", off, g);
			udp_say(l);
			if (!u_asked_at) {
				/* (the report's losses as datagrams, docs/UDP.md 4: a gap
				   counted once whatever its length, a burst of ten lost read
				   as one, and the Gateway's rate stayed where the bridge lost
				   a third, 13 Dec 2026; the fallback's count by gaps) */
				long d = (g + 1455) / 1456;
				u_first = now;
				u_asks += (unsigned long)(d < 64 ? d : 64);
				u_c_asks++;
			}
			else if (u_ask_wait < 2000)
				u_ask_wait *= 2;
			u_asked_at = now;
			u_all_asks++;
		}
	} else
		u_gap_at = 0;
	/* (ten times a second while it comes, twice when not: the Gateway sends
	   no further than the free bytes past what is acknowledged, and twice a
	   second with 62 KB free held it near 124 KB/s, whatever the link took,
	   13 Dec 2026) */
	if (now - u_report >= (u_got ? 100 : 500)) {
		long fr = cap - wr < UDP_WINDOW - ur_held(&ur) ? cap - wr : UDP_WINDOW - ur_held(&ur);
		snprintf(l, sizeof(l), "R %lu %lu %lu %ld\n", ur.next, u_got, u_asks, fr > 2048 ? fr - 2048 : 0);
		udp_say(l);
		u_report = now;
		u_got = u_asks = 0;
	}
	/* (a spell with the start, a pause or a long turn in it (a dialog, a
	   menu held) isn't judged: the Gateway's rate finding its level, and
	   what came while nothing read lost at the stack, are no loss of the
	   network's; the stand-in's --ui row fell back so, 13 Dec 2026) */
	if (state == PS_PAUSED || (u_tick && now - u_tick >= 500))
		u_spoilt = 1;
	u_tick = now;
	if (now - u_check >= 5000) {
		/* (more than a tenth asked again, 15 s running: the Gateway's rate has come down to its
		   least by then, 16 KB/s, and the network still loses too much) */
		if (!u_spoilt)
			u_bad5 = u_c_got > 20 && u_c_asks * 10 > u_c_got ? u_bad5 + 1 : 0;
		u_spoilt = 0;
		u_check = now, u_c_got = u_c_asks = 0;
		if (u_bad5 >= 3) {
			udp_fallback("more than a tenth lost for 15 s");
			return;
		}
	}
	/* (the TCP connection's end looked for with the report, twice a second:
	   a call to the stack each turn (the stand-in's does its serial work in
	   it) made the Falcon-4's turns 25 ms longer, 13 Dec 2026) */
	if (now - u_endchk >= 500) {
		u_endchk = now;
		r = net_read(sock, t, sizeof(t));	/* (nothing comes on it but its end) */
		if (r < 0)
			udp_close();	/* (the Gateway ended the session: the ring has what came) */
	}
}

static void close_sock(void)
{
	udp_close();
	if (sock >= 0)
		net_close(sock);
	sock = -1;
	if (fh >= 0)
		Fclose((short)fh);
	fh = -1;
}

static void enc(char *d, size_t n, const char *s)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t k = 0;
	for (; *s && k + 4 < n; s++) {
		unsigned char c = (unsigned char)*s;
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-._~", c))
			d[k++] = (char)c;
		else {
			d[k++] = '%';
			d[k++] = hex[c >> 4];
			d[k++] = hex[c & 15];
		}
	}
	d[k] = 0;
}

/* the asked size in the screen's pixels: the setting, else Auto's (auto_decide) */
static void asked(short *w, short *h)
{
	int s = prefs_size();
	if (s == 0)
		s = a_size;
	*w = af_w[s];
	*h = af_h[s];
	if (pix_w * 2 <= pix_h)		/* (pixels half as wide: twice as many across) */
		*w = (short)(*w * 2);
	if (*w > desk_w - 32)
		*w = (short)((desk_w - 32) & ~15);
	if (*h > desk_h - 80)
		*h = (short)(desk_h - 80);
}

static const char *fmt_name(void)
{
	switch (fmt) {
	case AVS_MONO: return "mono";
	case AVS_ST2: return "st2";
	case AVS_ST4: return "st4";
	case AVS_F6: return "f6";
	case AVS_F8: return "f8";
	case AVS_C8: return "c8";
	case AVS_TC16: return "tc16";
	}
	return "";
}

static int start(int join)
{
	static char req[1024], e[URL_MAX * 3];
	char err[100];
	static const short fps[] = { 1250, 625, 1000, 1250, 2500 };
	short w, h;
	long n, k;
	const char *gate = prefs_gate();
	if (!gate[0]) {
		alert(1, "[1][Where is the Gateway?|Give its address in|Options > Settings..., Gateway.][ OK ]");
		return 0;
	}
	if (!net_init()) {
		alert(1, "[3][There is no network: start STinG|or MiNTnet first.][ OK ]");
		return 0;
	}
	asked(&w, &h);
	{
		char id[ML_ID];
		/* a library video by its id and the account's key (videogate's
		   jf=: the Gateway reaches Jellyfin on its own machine); else the
		   address */
		if (lib_line(url, id))
			n = snprintf(req, sizeof(req), "GET /play?jf=%s&key=%s", id, lib_key_of());
		else {
			enc(e, sizeof(e), url);
			n = snprintf(req, sizeof(req), "GET /play?url=%s", e);
		}
	}
	n += snprintf(req + n, sizeof(req) - (size_t)n, "&fmt=%s&w=%d&h=%d&fps=%d&at=%lu.%03lu&par=%d", fmt_name(), w,
		      h, fps[prefs_fps() ? prefs_fps() : a_fps], at_ms / 1000, at_ms % 1000, (int)(100L * pix_w / pix_h));
	ahead_ms = 2000;		/* (videogate's own) */
	if (budget >= (1L << 20)) {
		n += snprintf(req + n, sizeof(req) - (size_t)n, "&ahead=10");	/* (memory for it: a reserve) */
		ahead_ms = 10000;
	}
	n += snprintf(req + n, sizeof(req) - (size_t)n, "%s&tenc=utf8", vs_request());	/* (the title: UTF-8, Hebrew kept) */
	/* the codebook's frames where the format has them and its book fits
	   (32-128 KB): an older Gateway sends V all the same */
	if (prefs_codebook() && vq_format() && book_gbs != gbs) {
		free(book);
		book = malloc((size_t)AVS_BOOK * (size_t)gbs);
		book_gbs = book ? gbs : 0;
	}
	if (prefs_codebook() && vq_format() && book)
		n += snprintf(req + n, sizeof(req) - (size_t)n, "&vq=1");
	/* the tiles where the Gateway's gauge finds they serve (TILES=1; an older Gateway sends V all the same) */
	if (prefs_tiles() && tile_book())
		n += snprintf(req + n, sizeof(req) - (size_t)n, "&tiles=1");
	/* a palette for each scene (videogate 1.13): applied where it is played (1.3); an older Gateway ignores it */
	n += snprintf(req + n, sizeof(req) - (size_t)n, "&scenes=1");
	if (prefs_colours() == COL_GREY)
		n += snprintf(req + n, sizeof(req) - (size_t)n, "&col=grey");
	else if (prefs_colours() == COL_BW)
		n += snprintf(req + n, sizeof(req) - (size_t)n, "&col=bw");
	if ((fmt == AVS_ST4 || fmt == AVS_ST2) && !prefs_own_colours()) {
		/* the screen's colours, for the Gateway to dither to */
		int i, np = fmt == AVS_ST4 ? 16 : 4;
		n += snprintf(req + n, sizeof(req) - (size_t)n, "&pal=");
		for (i = 0; i < np; i++) {
			short c[3];
			vq_color(vdi_h, pen_of(i), c);
			n += snprintf(req + n, sizeof(req) - (size_t)n, "%02x%02x%02x", c[0] * 255 / 1000, c[1] * 255 / 1000,
				      c[2] * 255 / 1000);
		}
	}
	udp_close();
	if (prefs_udp() && !file_name[0]) {
		char ue[60];
		udp = net_udp_open(gate, (unsigned short)prefs_port(), ue, sizeof(ue));
		if (udp >= 0 && net_udp_port(udp))
			n += snprintf(req + n, sizeof(req) - (size_t)n, "&udp=%u", net_udp_port(udp));
		else {
			if (udp < 0)
				evlog("UDP: no endpoint (%s): TCP", ue);
			udp_close();
		}
	}
	n += snprintf(req + n, sizeof(req) - (size_t)n, " HTTP/1.0\r\nHost: %s\r\n\r\n", gate);
	if (!join) {
		state = PS_CONNECTING;
		strip_update(STRIP_ALL);
		status("Connecting to the Gateway...");
	}
	conn_stop = 0;
	busy_bee(1);
	sock = net_open(gate, prefs_port(), err, sizeof(err));
	busy_bee(0);
	if (sock < 0 && join) {
		joining = 0;		/* (no join: what is in memory plays to its end) */
		evlog("Auto: no join, the Gateway doesn't answer: %s", err);
		return 0;
	}
	if (sock < 0) {
		state = PS_IDLE;
		strip_update(STRIP_ALL);
		status(!strcmp(err, "stopped") ? "Stopped." : "The Gateway doesn't answer.");
		if (strcmp(err, "stopped"))
			alert(1, "[1][The Gateway doesn't answer:|%.40s.|Is it on, with its video service?][ OK ]", err);
		return 0;
	}
	for (k = 0; k < n;) {
		long s = net_write(sock, req + k, n - k);
		if (s < 0) {
			close_sock();
			state = PS_IDLE;
			status("The Gateway closed the connection.");
			return 0;
		}
		k += s;
		if (!s && pf_idle)
			pf_idle();
	}
	rd = wr = 0;
	got_header = 0;
	q_seen = 0;
	have_head = 0;
	rq_size = prefs_size() ? prefs_size() : a_size;
	rq_fps = prefs_fps() ? prefs_fps() : a_fps;
	if (join) {
		evlog("Auto: asked the Gateway for %d x %d, %s a second, from %lu.%lu s", af_w[rq_size], af_h[rq_size],
		      af_fps_words[rq_fps], at_ms / 1000, at_ms % 1000 / 100);
		return 1;	/* (the video plays on from memory meanwhile) */
	}
	play_size = rq_size, play_fps = rq_fps;
	any_frame = ended = seeking = snd_tried = refill = 0;
	n_shown = n_late = 0;
	last_pts = at_ms;
	asked_sig = settings_sig();	/* (what this stream was asked with) */
	a_secs = a_go = joining = 0;	/* (Auto measures the new stream afresh) */
	a_wait0 = a_again = 0;
	vc_reset(budget, at_ms);	/* (a new stream: what was kept goes) */
	rate_most = 0;
	rd_last = rd_gap = 0;
	rx_snd_ms = VC_NONE;
	play_pos = 0;
	state = PS_WAITING;
	status("The Gateway is fetching the video...");
	{
		char *e = strstr(req, " HTTP/1.0"), *k = strstr(req, "&key=");
		if (e)
			*e = 0;		/* (the request's line alone, for the log) */
		if (k)		/* (the key in no log) */
			for (k += 5; *k && *k != '&'; k++)
				*k = '*';
		evlog("to the Gateway %s port %d: %s", gate, (int)prefs_port(), req);
		evlog("memory: %ld KB free, the stream's %ld KB, the video kept in up to %ld KB", (long)Malloc(-1L) / 1024,
		      cap / 1024, budget / 1024);
	}
	say("request sent");
	return 1;
}

static void stop_quiet(void);
static void take(void);
static void status_playing(void);

void player_play(const char *u, unsigned long from)
{
	if (strcmp(url, u)) {
		if (state != PS_IDLE && state != PS_ENDED)
			report_place(0);	/* (another video: where this one stopped) */
		rep_done = 0;
	} else if (state == PS_ENDED || state == PS_IDLE)
		rep_done = 0;		/* (the same again, from a place) */
	stop_quiet();
	if (!fmt && !(prefs_direct() && dv_url(u) && dv_capable(0) && DV_SCREEN)) {
		alert(1, "[1][EVideo plays on screens of 2, 4,|16 or 256 colours, true colour|and monochrome.][ OK ]");
		return;
	}
	if (!ring) {
		alert(1, "[3][EVideo: not enough memory|for the video.][ OK ]");
		return;
	}
	if (strcmp(url, u)) {
		total_ms = 0;		/* (another video: its length not known yet; Auto measures it) */
		a_settled = 0;
		a_ceiling = 0;
		a_link = 0;
	}
	file_name[0] = 0;
	snprintf(url, sizeof(url), "%s", u);
	at_ms = from;
	last_pts = from;	/* (the position shown from the jump's own while it connects) */
	if (prefs_direct() && dv_url(u) && dv_capable(0) && DV_SCREEN) {
		dv_start(u, from);	/* (an MP4's address: decoded here) */
		return;
	}
	direct = 0;
	start(0);
}

void player_open_dialog(void)
{
	char u[URL_MAX];
	if (!url_dialog(u, sizeof(u)))
		return;
	prefs_set_last(u);
	player_play(u, 0);
}

void player_stop(void)
{
	prefs_flush();		/* (Auto's step kept now, not only at quit) */
	if (state != PS_IDLE && state != PS_ENDED)
		report_place(0);
	stop_quiet();
}

static void stop_quiet(void)
{
	refill = 0;
	close_sock();
	vs_close();
	dv_stop();
	if (state != PS_IDLE && state != PS_ENDED) {
		state = PS_IDLE;
		status("Stopped.");
		strip_update(STRIP_ALL);
	}
}

/* what Settings ask the Gateway for (the picture's size and rate, its
   colours, the sound and its quality), as a number: the stream's own, kept
   when it is asked for, against Settings now. Changed while the video was
   paused or stopped (decided 9 Dec 2026): Play asks the Gateway again from
   the place, with them, not the video kept in memory */

static long settings_sig(void)
{
	return (((((((long)prefs_size() * 8 + prefs_fps()) * 8 + prefs_colours()) * 2 + prefs_own_colours()) * 2 +
		 prefs_sound()) * 16 + vs_quality(prefs_quality())) * 4 + prefs_codebook() * 2 + prefs_udp()) * 2 + prefs_tiles();
}

static int settings_changed(void)
{
	return !direct && url[0] && asked_sig >= 0 && settings_sig() != asked_sig;
}

void player_pause(void)
{
	unsigned long now = tos_ms();
	if (state == PS_PLAYING) {
		if (refill) {
			/* (held for the network: a pause from here, the clock where it was) */
			if (refill == 1)
				base += now - refill_at;
			refill = 0;
		}
		state = PS_PAUSED;
		paused_at = now;
		rd_last = 0;		/* (no reads paused: the gap from the next) */
		a_secs = 0;		/* (Auto's seconds again from the start: a pause isn't the processor's) */
		vs_pause();		/* (the sound given back meanwhile) */
		if (udp_on)
			udp_say("P\n");
		status("Paused.");
	} else if (state == PS_PAUSED && settings_changed()) {
		evlog("Settings changed while paused: the Gateway asked again from %lu.%lu s", player_pos_ms() / 1000,
		      player_pos_ms() % 1000 / 100);
		player_play(url, player_pos_ms());
		return;
	} else if (state == PS_PAUSED && sock >= 0 && !direct && url[0] && !vc_whole() &&
		   now - paused_at > PAUSE_DROPPED) {
		/* a pause longer than the Gateway waits for an Atari that doesn't
		   read (videogate's PAUSE_MAX, 10 minutes): its connection gone,
		   the video asked again from the place, not played to the end of
		   what is here and then stopped, its sound run dry (reported on
		   0.10, 10 Dec 2026) */
		evlog("paused %lu s, longer than the Gateway waits: asked again from %lu.%lu s", (now - paused_at) / 1000,
		      player_pos_ms() / 1000, player_pos_ms() % 1000 / 100);
		player_play(url, player_pos_ms());
		return;
	} else if (state == PS_PAUSED) {
		state = PS_PLAYING;
		base += now - paused_at;
		if (udp_on)
			udp_say("G\n");
		status_playing();
		if (!vs_resume()) {
			/* another program took the sound meanwhile: on without it,
			   the 200 Hz clock from where the sound stood */
			if (!snd_tail)
				base = now - vs_ms();
			vs_close();
			status("Another program has the sound: the video plays on without it.");
		}
	} else if ((state == PS_IDLE || state == PS_ENDED) && settings_changed()) {
		player_play(url, state == PS_ENDED ? 0 : player_pos_ms());	/* (Settings changed: asked again) */
		return;
	} else if ((state == PS_IDLE || state == PS_ENDED) && (url[0] || file_name[0]))
		player_seek(state == PS_ENDED ? 0 : player_pos_ms());	/* (from memory where it is there) */
	else if (state == PS_IDLE && prefs_last()[0])
		player_play(prefs_last(), 0);
	strip_update(STRIP_PLAY);
}

/* the picture as the Gateway's stream starts it: all zeros (f6: pens 192,
   planes 6 and 7 set) */
static void blank_off(void)
{
	memset(off, fmt == AVS_C8 ? 192 : 0, (size_t)off_need);	/* (c8: pen 192, as f6's) */
	deep_dirty = 1;
	if (fmt == AVS_F6) {
		long i;
		for (i = 12; i < off_need; i += 16)
			off[i] = off[i + 1] = off[i + 2] = off[i + 3] = 0xff;
	}
}

/* a jump in memory: the picture kept before ms, then the frames up to it
   unseen (packets()); 0 when ms isn't kept */
static int seek_kept(unsigned long ms)
{
	long pos;
	unsigned long at;
	const unsigned char *pic;
	if (!have_head || !off)
		return 0;
	if (vc_find(ms, &pos, &at, &pic)) {
		unsigned long f = vc_first_ms(), l = vc_last_ms();
		char t[100];
		if (f == VC_NONE || l == VC_NONE)
			snprintf(t, sizeof(t), "a jump to %lu.%lu s: nothing in memory: from the Gateway", ms / 1000,
				 ms % 1000 / 100);
		else
			snprintf(t, sizeof(t), "a jump to %lu.%lu s: not in memory (it holds %lu.%lu s to %lu.%lu s)",
				 ms / 1000, ms % 1000 / 100, f / 1000, f % 1000 / 100, l / 1000, l % 1000 / 100);
		say(t);
		return 0;
	}
	if (pic) {
		memcpy(off, pic, (size_t)off_need);
		deep_dirty = 1;
	} else
		blank_off();
	{
		/* (the colours the picture had: its own palette, or the stream's first at the start) */
		long pn = 0;
		const unsigned char *pp = pic ? vc_pal(pic, &pn) : pal0_len ? pal0_pkt : 0;
		AVS_PKT pk;
		if (!pic)
			pn = pal0_len;
		if (pp && pn > 0 && avs_next(pp, (unsigned long)pn, (unsigned long)pn, &pk) > 0 && pk.type == 'P') {
			got_palette(&pk);
			say(pic ? "the jump's palette: the picture's" : "the jump's palette: the stream's first");
		} else
			say("the jump's palette: none kept");
	}
	vs_close();		/* (the sound again from the first frame shown) */
	refill = 0;
	play_pos = pos;
	vc_playing(pos);
	seek_to = ms;
	seeking = 1;
	last_pts = ms;
	any_frame = ended = snd_tried = 0;
	a_secs = 0;
	fresh = 1;		/* (the picture whole on the screen with the first frame) */
	state = PS_PLAYING;
	strip_update(STRIP_ALL);
	{
		char l[60];
		snprintf(l, sizeof(l), "jump in memory to %lu.%lu s (from %lu.%lu s)", ms / 1000, ms % 1000 / 100,
			 at / 1000, at % 1000 / 100);
		say(l);
	}
	return 1;
}

void player_seek(unsigned long ms)
{
	if ((!url[0] && !file_name[0]) || state == PS_CONNECTING)
		return;
	if (total_ms && ms + 1000 > total_ms)
		ms = total_ms > 1000 ? total_ms - 1000 : 0;
	if (direct) {
		if (!dv_jump(ms))
			dv_start(dsrc, ms);	/* (from the key picture before it, the rest passed over) */
		return;
	}
	if ((!joining && seek_kept(ms)) || !url[0])
		return;		/* (a join on its way: from the Gateway, at the new step) */		/* (a file: all of it in memory, or not read that far yet) */
	player_play(url, ms);
}

/* ---- files: File > Open... and Save as... (decided 6 Dec 2026) ----

   A file is the stream as it came, in EVideo's own form: the head, the
   palette, then the frames and the end, with the pictures kept every few
   seconds of playing as K packets (u32 its time in ms, the picture in the
   screen's format) before the frame that follows each: a jump in an
   opened file goes from the nearest. It is played as the network would
   be read, all of it kept in memory: a file larger than EVideo's share
   is refused. */

int player_open_file(const char *path)
{
	long h, size;
	const char *b;
	player_stop();
	if (dv_file(path)) {
		/* an MP4: Direct's alone (decoded here) */
		const char *why;
		if (!dv_capable(&why) || !DV_SCREEN) {
			alert(1, "[1][EVideo can't play this MP4 here:|%.40s.][ OK ]",
			      !DV_SCREEN ? "Direct plays in 256 colours or true colour" : why);
			return 0;
		}
		b = strrchr(path, '\\');
		snprintf(file_name, sizeof(file_name), "%s", b ? b + 1 : path);
		url[0] = 0;
		total_ms = 0;
		return dv_start(path, 0);
	}
	if (!fmt) {
		alert(1, "[1][EVideo plays on screens of 2, 4,|16 or 256 colours, true colour|and monochrome.][ OK ]");
		return 0;
	}
	if (!ring)
		return 0;
	h = Fopen(path, 0);
	if (h < 0) {
		alert(1, "[1][EVideo can't open that file.][ OK ]");
		return 0;
	}
	size = Fseek(0L, (short)h, 2);
	Fseek(0L, (short)h, 0);
	if (size < 0 || size + size / 8 > budget) {
		Fclose((short)h);
		alert(1, "[1][This video is larger than the|memory EVideo can keep it in|(%ld KB of %ld KB).][ OK ]", size / 1024,
		      budget / 1024);
		return 0;
	}
	b = strrchr(path, '\\');
	snprintf(file_name, sizeof(file_name), "%s", b ? b + 1 : path);
	url[0] = 0;
	total_ms = 0;
	fh = (int)h;
	direct = 0;
	play_size = play_fps = 0;	/* (a file: its size as it was saved; no Auto) */
	joining = 0;
	at_ms = last_pts = 0;
	rd = wr = 0;
	got_header = 1;		/* (no HTTP answer: the packets at once) */
	have_head = 0;
	any_frame = ended = seeking = snd_tried = 0;
	n_shown = n_late = 0;
	vc_reset(budget, 0);
	play_pos = 0;
	state = PS_WAITING;
	status("Opening the video...");
	strip_update(STRIP_ALL);
	evlog("opened a file of %ld KB", size / 1024);
	say("file opened");
	return 1;
}

int player_can_save(void)
{
	return vc_whole() && head_len > 0 && state != PS_CONNECTING;
}

/* what goes to the file, through a piece of ST RAM (a chunk may be in TT
   RAM, which a hard disk's DMA may not reach: bigbuf.h) */
static unsigned char *wbuf;
static long wn, wcap, wtotal;
static int werr;
static short wfh;

static void wflush(void)
{
	if (wn && !werr && Fwrite(wfh, wn, wbuf) != wn)
		werr = 1;
	wtotal += wn;
	wn = 0;
}

static void wput(const unsigned char *d, long n)
{
	while (n > 0 && !werr) {
		long k = wcap - wn < n ? wcap - wn : n;
		memcpy(wbuf + wn, d, (size_t)k);
		wn += k, d += k, n -= k;
		if (wn == wcap)
			wflush();
	}
}

int player_save(const char *path)
{
	long h, pos = 0, end = vc_end(), pnext = -1, pn = 0, last_said = 0;
	unsigned long pms = 0;
	const unsigned char *pic = 0;
	int si = 0, ns = vc_snaps();
	if (!player_can_save())
		return 0;
	wcap = 16384;
	wbuf = (unsigned char *)Mxalloc(wcap, 0);
	if ((long)wbuf == -32 || !wbuf)		/* (TOS 1: Malloc's is ST RAM) */
		wbuf = (unsigned char *)Malloc(wcap);
	if ((long)wbuf <= 0) {
		alert(1, "[3][Not enough memory to save the video.][ OK ]");
		return 0;
	}
	h = Fcreate(path, 0);
	if (h < 0) {
		Mfree(wbuf);
		alert(1, "[1][EVideo can't write that file.][ OK ]");
		return 0;
	}
	wfh = (short)h, wn = wtotal = 0, werr = 0;
	busy_bee(1);
	wput(head_pkt, head_len);
	if (pal0_len)
		wput(pal0_pkt, pal0_len);
	if (si < ns)
		vc_snap_get(si, &pnext, &pms, &pic, &pn);
	while (!werr) {
		const unsigned char *b;
		long n;
		while (pnext >= 0 && pnext <= pos) {
			if (pnext == pos) {
				unsigned char k[12];
				long body = 4 + pn;
				k[0] = 'K', k[1] = 0, k[2] = k[3] = 0;
				k[4] = (unsigned char)(body >> 24), k[5] = (unsigned char)(body >> 16);
				k[6] = (unsigned char)(body >> 8), k[7] = (unsigned char)body;
				k[8] = (unsigned char)(pms >> 24), k[9] = (unsigned char)(pms >> 16);
				k[10] = (unsigned char)(pms >> 8), k[11] = (unsigned char)pms;
				{
					long ppn = 0;
					const unsigned char *pp = vc_pal(pic, &ppn);
					if (pp && ppn > 0)
						wput(pp, ppn);	/* (its colours first: a jump in the file) */
				}
				wput(k, 12);
				wput(pic, pn);
			}
			pnext = ++si < ns && !vc_snap_get(si, &pnext, &pms, &pic, &pn) ? pnext : -1;
		}
		if (pos >= end)
			break;
		n = vc_get(pos, &b);
		if (n <= 0) {
			werr = 1;
			break;
		}
		wput(b, n);
		pos += n;
		if (pos - last_said >= (256L << 10)) {
			char t[40];
			last_said = pos;
			snprintf(t, sizeof(t), "Saving: %ld%%", pos * 100 / end);
			status(t);
		}
	}
	wflush();
	Fclose(wfh);
	Mfree(wbuf);
	busy_bee(0);
	if (werr) {
		Fdelete(path);
		alert(1, "[1][The video couldn't be written:|is the disk full?][ OK ]");
		status("Not saved.");
		return 0;
	}
	evlog("saved the video: %ld KB, %d pictures kept", wtotal / 1024, ns);
	say("saved");
	status("Saved.");
	return 1;
}

void player_skip(int seconds)
{
	long t = (long)player_pos_ms() + seconds * 1000L;
	if (state < PS_WAITING)
		return;
	player_seek(t < 0 ? 0 : (unsigned long)t);
}

/* a turn's work between event calls: the family's slice of background
   work (bgwork.h: 40 ms on a 68020 or better, 80 on a 68000, under the
   guidelines' job times of 50 and 100), set at the start by the _CPU
   cookie. Frames stop when the next would pass it, reads too */
static unsigned long turn_t0, read_ms, frame_ms;
static int skipped;		/* the last turn left its read out */

/* ---- the stream ---- */

static void fail(const char *why)
{
	close_sock();
	vs_close();
	state = PS_IDLE;
	strip_update(STRIP_ALL);
	status(why);
	alert(1, "[1][%.120s][ OK ]", why);
}

static int got_head(const AVS_PKT *p)
{
	const char *why;
	long need;
	int same;
	if (avs_head(p, &head, &why)) {
		fail(why);
		return 0;
	}
	if (head.format != fmt) {
		fail(file_name[0] ? "This video was saved on a screen of another kind: it plays only on one with as many colours." :
		     "The Gateway sent another picture format than asked for.");
		return 0;
	}
	/* the title in Atari's own characters: UTF-8 where the head says so
	   (tenc=utf8: Hebrew and every script), else Latin-1 (an older Gateway,
	   a file saved by 0.6 or before) */
	{
		long on;
		char *t = cs_to_atari(head.title, (long)strlen(head.title), (p->flags & 1) ? CS_UTF8 : CS_LATIN1, &on);
		if (t) {
			snprintf(head.title, sizeof(head.title), "%.*s", (int)on, t);
			free(t);
		}
	}
	head_len = 8 + (long)p->len;
	if (head_len > (long)sizeof(head_pkt))
		head_len = 0;
	else
		memcpy(head_pkt, p->body - 8, (size_t)head_len);
	pal_len = pal0_len = tpal_len = 0;
	pal_taken = 0;
	evlog("the video: \"%s\", %d x %d, %d.%02d frames a second, %lu s", head.title, head.w, head.h,
	      head.fps100 / 100, head.fps100 % 100, head.duration_ms / 1000);
	need = (long)(head.w / 16) * gbs * head.h;
	/* a jump in the same video, the same size: the picture stays on the
	   screen until the new stream's first frame is whole (fresh), not
	   black meanwhile (a fault of 0.3) */
	same = off && off_need == need && off_w == head.w && off_h == head.h;
	if (!same) {
		free(off);
		off = malloc((size_t)need);
		if (!off) {
			fail("Not enough memory for the picture.");
			return 0;
		}
		off_need = need, off_w = head.w, off_h = head.h;
	}
	off_stride = (long)(head.w / 16) * gbs;
	if (deep && !same) {
		free(dpic);
		dpic_stride = (long)head.w * tcf.bytes;
		dpic = malloc((size_t)(dpic_stride * head.h));
		if (!dpic) {
			fail("Not enough memory for the picture.");
			return 0;
		}
	}
	fresh = 1;
	blank_off();		/* (the picture as the Gateway thinks the Atari has it) */
	have_head = 1;
	rx_head = head;
	if (head.duration_ms)
		total_ms = at_ms + head.duration_ms;
	main_title(head.title);
	if (!same) {
		main_resize();
		main_redraw(0);
	}
	return 1;
}

static void got_palette(const AVS_PKT *p)
{
	int first, count, i;
	const unsigned char *rgb;
	if (avs_palette(p, &first, &count, &rgb))
		return;
	pal_len = 8 + (long)p->len;
	if (pal_len > (long)sizeof(pal_pkt))
		pal_len = 0;
	else
		memcpy(pal_pkt, p->body - 8, (size_t)pal_len);
	if (FULL8 && (first < 16 || first + count > 255)) {
		/* GEM's registers, 0-15 and 255 (the menus, the windows, the
		   desktop), never the picture's, whatever a Gateway sends: one
		   older than the f8 of 10 Dec 2026 sends 0-255 (the picture's
		   few pixels in those pens then show GEM's colours) */
		int cut = first < 16 ? 16 - first : 0;
		evlog("the Gateway's palette %d-%d: GEM's 0-15 and 255 kept (an older Gateway)", first, first + count - 1);
		rgb += cut * 3;
		count -= cut;
		first += cut;
		if (first + count > 255)
			count = 255 - first;
		if (count < 0)
			count = 0;
	}
	pal_first = (short)first;
	pal_n = (short)(count > (FULL8 ? 256 : 64) ? (FULL8 ? 256 : 64) : count);
	for (i = 0; i < pal_n; i++) {
		pal_rgb[i][0] = (short)((rgb[i * 3] * 1000L + 127) / 255);
		pal_rgb[i][1] = (short)((rgb[i * 3 + 1] * 1000L + 127) / 255);
		pal_rgb[i][2] = (short)((rgb[i * 3 + 2] * 1000L + 127) / 255);
	}
	if (pal_held) {
		player_topped(0);
	}
	if (ours_on_top())
		player_topped(1);	/* (one of EVideo's windows on top: the Performance window too) */
}

/* a checked frame: into the picture off the screen, and into the screen */
/* the formats the codebook has (st4, f6, f8, tc16) */
/* a group's bytes in the stream (f6: 12, where the screen's are 16) */
static int gbs_in(void)
{
	return fmt == AVS_F6 ? 12 : gbs;
}

/* MOVEP: the 68000 to the 68040; not the 68060 (no MOVEP), the ColdFire, nor an Apollo 68080 (not trusted) */
static int tile_movep(void)
{
#ifdef __mcoldfire__
	return 0;
#else
	static int m = -1;
	if (m < 0)
		m = get_cookie(0x5F435055L) < 60 && !cpu_is_080();
	return m;
#endif
}

/* the formats the tiles have (st4, f6, f8) */
static int tile_format(void)
{
	return fmt == AVS_ST4 || fmt == AVS_F6 || fmt == AVS_F8;
}

/* the tiles' book, made when it is first wanted (the request's, or a saved file's T frames): 1 when there is one */
static int tile_book(void)
{
	if (!tile_format())
		return 0;
	if (tbook_bytes != 4 * gbs_in()) {
		free(tbook);
		tbook = malloc((size_t)AVS_TILES * 4 * (size_t)gbs_in());
		tbook_bytes = tbook ? (short)(4 * gbs_in()) : 0;
	}
	return tbook != 0;
}

static int vq_format(void)
{
	return fmt == AVS_ST4 || fmt == AVS_F6 || fmt == AVS_F8 || fmt == AVS_TC16;
}

/* past a run's cnt groups in the stream (r at its first): a V's bytes
   each, a Q's u16 each and the bytes of those that come whole */
static const unsigned char *past(const unsigned char *r, unsigned long cnt)
{
	long gin = fmt == AVS_F6 ? 12 : gbs;	/* (f6: 12 bytes a group in the stream) */
	if (!qf)
		return r + cnt * gin;
	while (cnt--) {
		unsigned e = (unsigned)(r[0] << 8 | r[1]);
		r += 2;
		if (e & 0x8000)
			r += gin;
	}
	return r;
}

/* a checked frame's runs (src at its run count) into a picture of the
   screen's format, dst its first line, stride its bytes a line */
static void apply(const unsigned char *src, unsigned char *dst, long stride)
{
	if (tf) {
		/* (the 68060 has no MOVEP: common's byte-store tiles; the ColdFire's too) */
		if (!tile_movep())
			vid_frame_tb(src, dst, stride, head.w / 8, head.h / 8, gbs_in() / 2, tbook);
		else
			vid_frame_t(src, dst, stride, head.w / 8, head.h / 8, gbs_in() / 2, tbook);
	} else if (qf) {
		if (fmt == AVS_F6)
			vid_frame_q6(src, dst, stride, head.w / 16, book);
		else
			vid_frame_q(src, dst, stride, head.w / 16, shift, book);
	} else if (fmt == AVS_F6)
		vid_frame6(src, dst, stride, head.w / 16);
	else
		vid_frame(src, dst, stride, head.w / 16, shift);
}

/* a frame's runs (vid_frame's, from src: u16 runs, then each u16 the
   groups passed over, u16 its groups, the groups) walked: each row's piece
   from off made the screen's form in dpic, and with scr, from dpic to the
   screen too */
static void deep_runs(const unsigned char *src, unsigned char *scr, long bpl)
{
	unsigned runs = (unsigned)(src[0] << 8 | src[1]), i;
	const unsigned char *r = src + 2;
	unsigned long pos = 0, upr = (unsigned long)head.w / 16;
	long px = tcf.bytes * 16L;
	for (i = 0; i < runs; i++) {
		unsigned long cnt;
		pos += (unsigned long)(r[0] << 8 | r[1]);
		cnt = (unsigned long)(r[2] << 8 | r[3]);
		r = past(r + 4, cnt);
		while (cnt) {
			unsigned long y = pos / upr, x = pos % upr, n = upr - x;
			unsigned char *d = dpic + (long)y * dpic_stride + (long)x * px;
			if (n > cnt)
				n = cnt;
			if (!scr)
				tc_row(&tcf, (const uint16_t *)(off + (long)y * off_stride + (long)x * 32), d, (long)n * 16);
			else
				memcpy(scr + (long)y * bpl + (long)x * px, d, (size_t)((long)n * px));
			pos += n;
			cnt -= n;
		}
	}
}

/* a Q frame's groups to the screen from off, where apply() put them: a Q
   applied twice took its book's numbers the second time after the frame had
   put its new groups in their places, and a group named before its place
   was taken again later in the frame came out as the new one (the book full,
   its oldest the background's: dashes over the still parts, 13 Dec 2026) */
static void copy_runs(const unsigned char *src, unsigned char *scr, long bpl)
{
	unsigned runs = (unsigned)(src[0] << 8 | src[1]), i;
	const unsigned char *r = src + 2;
	unsigned long pos = 0, upr = (unsigned long)head.w / 16;
	for (i = 0; i < runs; i++) {
		unsigned long cnt;
		pos += (unsigned long)(r[0] << 8 | r[1]);
		cnt = (unsigned long)(r[2] << 8 | r[3]);
		r = past(r + 4, cnt);
		while (cnt) {
			unsigned long y = pos / upr, x = pos % upr, n = upr - x;
			if (n > cnt)
				n = cnt;
			memcpy(scr + (long)y * bpl + (long)x * gbs, off + (long)y * off_stride + (long)x * gbs,
			       (size_t)((long)n * gbs));
			pos += n;
			cnt -= n;
		}
	}
}

/* through the VDI (no screen to write to: a graphics card under fVDI):
   the band of rows a frame's runs touched redrawn, not the whole picture */
static void redraw_runs(const unsigned char *src)
{
	unsigned runs = (unsigned)(src[0] << 8 | src[1]), i;
	const unsigned char *r = src + 2;
	unsigned long pos = 0, upr = (unsigned long)head.w / 16, y0 = ~0UL, y1 = 0;
	GRECT b = pic;
	for (i = 0; i < runs; i++) {
		unsigned long cnt;
		pos += (unsigned long)(r[0] << 8 | r[1]);
		cnt = (unsigned long)(r[2] << 8 | r[3]);
		r = past(r + 4, cnt);
		if (!cnt)
			continue;
		if (pos / upr < y0)
			y0 = pos / upr;
		pos += cnt;
		if ((pos - 1) / upr > y1)
			y1 = (pos - 1) / upr;
	}
	if (y0 > y1)
		return;		/* (nothing changed) */
	b.y = (short)(pic.y + (short)y0);
	b.h = (short)(y1 - y0 + 1);
	main_redraw(&b);
}

/* a T frame's changed tiles (src at its u16 count of new tiles): with scr, each tile's group row (the screen's
   bytes) copied from the picture off the screen (its neighbour's bytes in the same words with it: the same
   as off holds); with y0 and y1, the tile rows they span (y0 > y1: none) */
static void tiles_walk(const unsigned char *src, unsigned char *scr, long bpl, unsigned long *y0, unsigned long *y1)
{
	unsigned long n = (unsigned long)(src[0] << 8 | src[1]), x, y, tx = (unsigned long)head.w / 8, ty = (unsigned long)head.h / 8;
	const unsigned char *r = src + 2 + n * (2 + (unsigned long)gbs_in() * 4);
	if (y0)
		*y0 = ~0UL, *y1 = 0;
	for (x = 0; x < tx; x++)
		for (y = 0; y < ty; y += 32) {
			unsigned long m = (unsigned long)r[0] << 24 | (unsigned long)r[1] << 16 | (unsigned long)r[2] << 8 | r[3], k;
			r += 4;
			for (k = 0; k < 32 && y + k < ty; k++) {
				long row, o;
				if (m >> (31 - k) & 1)
					continue;
				r += 2;
				if (y0) {
					if (y + k < *y0)
						*y0 = y + k;
					if (y + k > *y1)
						*y1 = y + k;
				}
				if (!scr)
					continue;
				o = (long)(x >> 1) * gbs;
				for (row = (long)(y + k) * 8; row < (long)(y + k) * 8 + 8; row++)
					memcpy(scr + row * bpl + o, off + row * off_stride + o, (size_t)gbs);
			}
		}
}

/* show()'s on a screen of another form than the stream's (deep) */
static void show_deep(const unsigned char *src)
{
	short mx, my, mb, d;
	if (fresh || deep_dirty) {
		fresh = 0;
		deep_dirty = 1;		/* (made whole by copy_rect) */
		main_redraw(&pic);
		return;
	}
	if (tf) {
		deep_dirty = 1;		/* (the tiles' frame: the whole picture made the screen's, as after a jump) */
		main_redraw(&pic);
		return;
	}
	deep_runs(src, 0, 0);
	if (bytes_line() && main_whole(&pic)) {
		long bpl = bytes_line();
		int hide, took;
		graf_mkstate(&mx, &my, &mb, &d);
		hide = mx >= pic.x - 16 && mx < pic.x + pic.w && my >= pic.y - 16 && my < pic.y + pic.h;
		took = aes_count() != 1 || !(mb & 1);
		if (took)
			wind_update(BEG_UPDATE);
		if (hide)
			graf_mouse(M_OFF, 0);
		deep_runs(src, Logbase() + (long)pic.y * bpl + (long)pic.x * tcf.bytes, bpl);
		if (hide)
			graf_mouse(M_ON, 0);
		if (took)
			wind_update(END_UPDATE);
	} else if (!bytes_line())
		redraw_runs(src);
	else
		main_redraw(&pic);
}

static void show(const AVS_PKT *p)
{
	const unsigned char *src = p->body + 4;
	short mx, my, mb, d;
	qf = p->type == 'Q';
	tf = p->type == 'T';
	apply(src, off, off_stride);
	if (deep) {
		show_deep(src);
		return;
	}
	if (fresh) {
		/* (a new stream's first frame: the whole picture, over what
		   the screen kept from before the jump) */
		fresh = 0;
		main_redraw(&pic);
		return;
	}
	if (bytes_line() && main_whole(&pic)) {
		unsigned char *scr = Logbase() + (long)pic.y * bytes_line() + (long)(pic.x / 16) * gbs;
		int hide, took;
		graf_mkstate(&mx, &my, &mb, &d);
		hide = mx >= pic.x - 16 && mx < pic.x + pic.w && my >= pic.y - 16 && my < pic.y + pic.h;
		/* (not on TOS with the button held, a press tracked meanwhile:
		   BEG_UPDATE would wait for the release and take it, click.h) */
		took = aes_count() != 1 || !(mb & 1);
		if (took)
			wind_update(BEG_UPDATE);
		if (hide)
			graf_mouse(M_OFF, 0);
		if (tf)
			tiles_walk(src, scr, bytes_line(), 0, 0);
		else if (qf)
			copy_runs(src, scr, bytes_line());
		else
			apply(src, scr, bytes_line());
		if (hide)
			graf_mouse(M_ON, 0);
		if (took)
			wind_update(END_UPDATE);
	} else if (!bytes_line()) {
		if (tf) {
			unsigned long y0, y1;
			tiles_walk(src, 0, 0, &y0, &y1);
			if (y0 <= y1) {
				GRECT b = pic;
				b.y = (short)(pic.y + (short)(y0 * 8));
				b.h = (short)((y1 - y0 + 1) * 8);
				main_redraw(&b);
			}
		} else
			redraw_runs(src);
	} else
		main_redraw(&pic);
}

/* ---- Auto (decided 7 Dec 2026) ----

   With the size or the rate on Auto, each video is measured: after
   AUTO_WARM s of playing, AUTO_SECS s of the processor's time (c_busy;
   of it c_var, what grows with the picture) and of the stream's bytes for
   each second of video. Each size and rate Settings leaves open is costed
   by its pixels times its frames: the part that grows scaled to it, the
   rest as it is (autofit.c). The largest at AF_CPU % or under, with its stream
   within four fifths of the fastest the network was seen to bring (the
   Gateway sends its first seconds as fast as the link takes them), is
   kept in the INF (AUTO=), and the video changes to it once, from where
   it is: a later video starts there. Too much (a tenth of the frames
   late or not shown, or the sound short; not the processor busy alone,
   decided 10 Dec 2026): the largest smaller one that fits. */

static const short fps_x100[5] = { 0, 625, 1000, 1250, 2500 };

static int a_fits(int s)
{
	long w = af_w[s];
	if (pix_w * 2 <= pix_h)
		w *= 2;
	return w <= desk_w - 32 && af_h[s] <= desk_h - 80;
}

static int a_on(void)
{
	return (!prefs_size() || !prefs_fps()) && url[0] && fh < 0 && !direct;
}

/* Auto sound (0.14, decided 13 Dec 2026: the picture comes before the
   sound): in a 10 s spell, a hold for the network, or a fifth of the
   frames not come with the processor not the cause (the Gateway leaving
   them out for the link): the sound one quality lower, from where the video
   is (as a setting changed); at most once a half minute */
static unsigned long ss_shown, ss_refill, ss_at, ss_busy;

static void snd_short_check(unsigned long now, unsigned long dt)
{
	unsigned long shown = c_shown - ss_shown, holds = n_refill - ss_refill;
	unsigned long busy = dt ? (c_busy - ss_busy) * 100UL / dt : 0;	/* (the processor's %) */
	unsigned long due = head.fps100 ? dt * (unsigned long)head.fps100 / 100000UL : 0;
	int short_ = state == PS_PLAYING && !seeking && !joining && vs_on() && url[0] && fh < 0 && !direct &&
		     ss_at && (holds > 0 || (due > 10 && shown * 5 < due * 4 && busy < 80));
	ss_shown = c_shown, ss_refill = n_refill, ss_busy = c_busy;
	if (!ss_at)
		ss_at = now;
	if (!short_ || now - ss_at < 30000)
		return;
	if (vs_lower()) {
		ss_at = now;
		player_play(url, player_pos_ms());	/* (the Gateway asked again with the sound lower) */
	}
}

static void auto_decide(unsigned long now)
{
	unsigned long dt = now - a_t;
	AF_IN in;
	int s, bs, bf, over;
	long ceil;
	in.size = play_size;
	in.fps = play_fps;
	in.cpu = dt ? (long)((c_busy - a_busy) * 10000UL / dt) : 0;
	in.var = dt ? (long)((c_var - a_var) * 10000UL / dt) : 0;
	in.shown = (long)(c_shown - a_shown);
	in.late = (long)(c_late - a_late);
	in.due = (long)(dt * (unsigned long)fps_x100[in.fps] / 100000UL);
	in.underruns = (vs_on() ? vs_underruns() - a_under : 0) + (long)(n_refill - a_refill);	/* (a hold for the network: one) */
	in.fixed_size = prefs_size();
	in.fixed_fps = prefs_fps();
	in.ceiling = a_ceiling;
	in.kbs = dt ? (long)((c_bytes - a_bytes) * 1000UL / dt / 1024) : 0;	/* (the lead here: what arrives, the stream) */
	in.link = (long)a_link;
	for (s = 0; s < AF_SIZES; s++)
		in.fits[s] = s && a_fits(s);
	over = af_step(&in, &bs, &bf, &ceil);
	a_ceiling = ceil;
	evlog("Auto: the processor %ld%% (the picture's %ld%%), %ld frames shown of %ld due, %ld late, the sound short "
	      "%ld times, the stream %ld KB/s of the network's %ld, at %d x %d, %s a second: %s %d x %d, %s a second",
	      in.cpu / 100, in.var / 100, in.shown, in.due, in.late, in.underruns, in.kbs, in.link,
	      af_w[in.size], af_h[in.size], af_fps_words[in.fps],
	      bs == in.size && bf == in.fps ? "stays at" : over ? "down to" : "up to", af_w[bs], af_h[bs], af_fps_words[bf]);
	if (!prefs_size())
		a_size = bs;
	if (!prefs_fps())
		a_fps = bf;
	prefs_set_auto(a_size, a_fps);	/* (written with the INF when the video stops or ends) */
	if (bs != in.size || bf != in.fps)
		a_go = 1;	/* (the next turn: the join) */
	else
		a_again = now + 30000;	/* (as it is now: measured again in half a minute, the network
					   or the picture's cost may have changed; 0.8 settled the video) */
}

/* once a second while it plays: a measure each step, AUTO_SECS after AUTO_WARM */
static void auto_second(unsigned long now)
{
	if (!a_on() || a_settled || joining || a_go || seeking || !any_frame || !play_size || refill)
		return;
	if (a_again && now < a_again)
		return;
	a_again = 0;
	if (!a_secs) {
		/* a measure begun only with the Gateway's lead here (three quarters
		   of it): before, the network's reads catch up faster than the
		   video plays and their time isn't the step's (0.8 measured 59% on
		   a Falcon at 160 x 96, its picture's 20%); after 20 s without it
		   (a network that never gets ahead) measured as it is */
		unsigned long last = vc_last_ms(), c = clock_ms(now);
		long ready = last == VC_NONE || last < c ? 0 : (long)(last - c);
		if (ready < ahead_ms * 3 / 4 && sock >= 0) {
			if (!a_wait0)
				a_wait0 = now;
			if (now - a_wait0 < 20000)
				return;
		}
		a_wait0 = 0;
	}
	if (++a_secs == AUTO_WARM) {
		a_t = now;
		a_busy = c_busy;
		a_var = c_var;
		a_shown = c_shown;
		a_late = c_late;
		a_bytes = c_bytes;
		a_under = vs_on() ? vs_underruns() : 0;
		a_refill = n_refill;
	} else if (a_secs == AUTO_WARM + AUTO_SECS) {
		a_secs = 0;
		auto_decide(now);
	}
}

/* a step taken: the new size and rate asked of the Gateway from the next
   frame's time on, while what is in memory plays on (no gap where the
   Gateway answers before it runs out); joined when it is reached */
static void join(void)
{
	unsigned long period = head.fps100 ? 100000UL / head.fps100 : 80, last;
	take();				/* (what has come, into memory first) */
	last = vc_last_ms();
	if (sock < 0 || joining || last == VC_NONE || (total_ms && last + period + 1000 >= total_ms)) {
		a_settled = 1;		/* (all of it here, or nearly: the next video starts at the step) */
		return;
	}
	close_sock();
	rd = wr = 0;
	at_ms = join_at = last + period;
	joining = 1;
	start(1);
}

/* the info line while it plays: the size and rate (decided 7 Dec 2026; the
   time is the strip's) */
static void status_playing(void)
{
	char t[60];
	if (!play_size) {
		status("Playing.");	/* (a file: as it was saved) */
		return;
	}
	snprintf(t, sizeof(t), "%s%d x %d, %s frames a second", prefs_size() && prefs_fps() ? "" : "Auto: ",
		 af_w[play_size], af_h[play_size], af_fps_words[play_fps]);
	status(t);
}

/* the sound's clock standing with sound written ahead of it (a DMA that
   doesn't run: an emulator without sound, a machine whose sound is
   broken) would hold the video at its place for ever: after 2.5 s of it,
   on without the sound, the 200 Hz clock from where it stood, as when
   another program has the sound; not opened again until EVideo starts
   again. Each second's (the time paused passed over) */
static void snd_watch(void)
{
	static unsigned long ms, moved, seen;
	unsigned long now = tos_ms(), v;
	if (!vs_playing() || snd_tail || refill) {
		seen = 0;	/* (held for the network: its place stands by design) */
		return;
	}
	v = vs_ms();
	if (!seen || now - seen > 1500 || v != ms) {
		ms = v;
		moved = seen = now;
		return;
	}
	seen = now;
	/* (half a second written ahead at least: a sound that doesn't run.
	   Less is a sound run dry, the network behind, which comes back; it
	   once took the sound away for good, reported on 0.10, 10 Dec 2026) */
	if (now - moved >= 2500 && vs_ahead_ms() >= 500) {
		evlog("sound: its place stood %lu ms with %ld ms written ahead: on without it", now - moved,
		      vs_ahead_ms());
		base = now - v;
		vs_close();
		snd_dead = 1;
		seen = 0;
	}
}

/* the video ready, said to the Gateway each second (videogate 1.7's Fit):
   "K ready_ms kbs" on the TCP connection; the Gateway raises its threshold,
   then leaves frames out evenly, where it runs low (decided 13 Dec 2026:
   the stream fitted to the link, not 2 s holds) */
static int fit_on;
static unsigned long fit_bytes;

static void fit_say(unsigned long now)
{
	char l[40];
	unsigned long last = vc_last_ms(), c = clock_ms(now);
	long ready = last == VC_NONE || last < c ? 0 : (long)(last - c);
	if (!fit_on || sock < 0)
		return;
	snprintf(l, sizeof(l), "K %ld %lu\n", ready, (c_bytes - fit_bytes) / 1024);
	fit_bytes = c_bytes;
	net_write(sock, l, (long)strlen(l));
}

static void second(void)
{
	char s[80];
	unsigned long t = player_pos_ms() / 1000, l = player_len_ms() / 1000;
	/* (the time is the strip's; the info line has the size and rate:
	   the rigs' console still has it each second) */
	if (l)
		snprintf(s, sizeof(s), "EVIDEO status: Playing: %lu:%02lu of %lu:%02lu\n", t / 60, t % 60, l / 60, l % 60);
	else
		snprintf(s, sizeof(s), "EVIDEO status: Playing: %lu:%02lu\n", t / 60, t % 60);
	nf_debug(s);
	if (nf_on && vs_on()) {
		char l[100];
		snprintf(l, sizeof(l), "EVIDEO sound ahead %ld ms, underruns %ld, clock %lu, last %lu, kept to %lu\n",
			 vs_ahead_ms(), vs_underruns(), vs_ms(), last_pts, vc_last_ms());
		nf_debug(l);	/* (the rigs': the sound's lead, as it plays) */
	}
	snd_watch();
	strip_update(STRIP_TIME);
}

static unsigned long be32(const unsigned char *b)
{
	return (unsigned long)b[0] << 24 | (unsigned long)b[1] << 16 | (unsigned long)b[2] << 8 | b[3];
}

/* the packets whole in the ring, taken: the head, the palette and the
   Gateway's words used at once; each frame checked, its time made the
   video's own, and kept with the end in memory (vidcache) to be played.
   Stops where memory has no room yet: the ring fills, and the reads wait */
static void take(void)
{
	int r;
	while (rd < wr) {
		AVS_PKT p;
		long k = avs_next(ring + rd, (unsigned long)(wr - rd), (unsigned long)cap - 16, &p);
		if (k < 0) {
			fail("The video's stream is damaged.");
			return;
		}
		if (k == 0)
			break;
		if (!have_head) {
			if (joining) {
				/* a join's new head: checked, into memory as its marker */
				const char *why;
				if (avs_head(&p, &rx_head, &why) || rx_head.format != fmt) {
					fail("The Gateway sent another picture format than asked for.");
					return;
				}
				if ((r = vc_put(ring + rd, k, VC_NONE)) != 0) {
					if (r < -1)
						fail(NO_MEMORY);
					break;
				}
				joining = 2;
				have_head = 1;
			} else if (!got_head(&p))
				return;
		} else if (p.type == 'P' && (joining || pal_taken)) {
			if ((r = vc_put(ring + rd, k, VC_NONE)) != 0) {	/* (its palette: a marker too) */
				if (r < -1)
					fail(NO_MEMORY);
				break;
			}
			if (8 + (long)p.len <= (long)sizeof(tpal_pkt))
				tpal_len = 8 + (long)p.len, memcpy(tpal_pkt, p.body - 8, (size_t)tpal_len);
		} else if (p.type == 'P') {
			got_palette(&p);
			pal_taken = 1;
			if (pal_len)
				pal0_len = tpal_len = pal_len, memcpy(pal0_pkt, pal_pkt, (size_t)pal_len);
		}
		else if (p.type == 'W') {
			if (state == PS_WAITING && p.len > 2) {
				char t[60];
				unsigned long i;
				for (i = 2; i < p.len && i - 2 < sizeof(t) - 1 && p.body[i]; i++)
					t[i - 2] = (char)p.body[i];
				t[i - 2] = 0;
				status(t);
			}
		} else if (p.type == 'V' || (p.type == 'Q' && book) || (p.type == 'T' && tile_book())) {
			unsigned long ms;
			unsigned char *t = ring + rd + 8;
			if (p.type == 'Q' && !q_seen) {
				q_seen = 1;
				say("the codebook's frames (Q)");
			}
			if (p.type == 'T' && !t_seen) {
				t_seen = 1;
				say("the tiles' frames (T)");
			}
			if (avs_check_frame(&p, &rx_head, &ms)) {
				fail("The video's stream is damaged.");
				return;
			}
			ms += at_ms;
			t[0] = (unsigned char)(ms >> 24), t[1] = (unsigned char)(ms >> 16);
			t[2] = (unsigned char)(ms >> 8), t[3] = (unsigned char)ms;
			if ((r = vc_put(ring + rd, k, ms)) != 0) {
				if (r < -1)
					fail(NO_MEMORY);
				break;		/* (no room yet: the frames played first) */
			}
		} else if (p.type == 'A') {
			unsigned long ms;
			const unsigned char *d;
			long dn;
			unsigned char *t = ring + rd + 8;
			if (avs_sound(&p, &rx_head, &ms, &d, &dn)) {
				fail("The video's stream is damaged.");
				return;
			}
			ms += at_ms;	/* (the video's own time, as a frame's) */
			t[0] = (unsigned char)(ms >> 24), t[1] = (unsigned char)(ms >> 16);
			t[2] = (unsigned char)(ms >> 8), t[3] = (unsigned char)ms;
			if ((r = vc_put(ring + rd, k, VC_NONE)) != 0) {
				if (r < -1)
					fail(NO_MEMORY);
				break;
			}
			rx_snd_ms = ms;
		} else if (p.type == 'E') {
			if ((r = vc_put(ring + rd, k, VC_NONE)) != 0) {
				if (r < -1)
					fail(NO_MEMORY);
				break;
			}
			vc_ended();
		} else if (p.type == 'K' && (long)p.len == 4 + off_need) {
			/* a file's picture kept (Save as... wrote the ones in memory):
			   a place to jump to, before the frame that follows it */
			vc_snap_pal(vc_end(), be32(p.body), p.body + 4, off_need, tpal_pkt, tpal_len);
		}
		rd += k;
		if (tos_ms() - turn_t0 >= TURN_MS)
			break;
	}
	if (rd == wr)
		rd = wr = 0;
	else if (rd > cap / 2 || (rd > 0 && cap - wr < 65536)) {
		/* (also with the ring nearly full: a packet over half of it, a whole
		   frame of 640 x 360 in true colour, 460 KB of the 512, that began
		   before its middle never had room to come whole, and the video held
		   for ever, "the memory full with 0 ms of it here", a FireBee's 0.14
		   by UDP, 14 Dec 2026) */
		memmove(ring, ring + rd, (size_t)(wr - rd));
		wr -= rd;
		rd = 0;
	}
}

/* a jump in memory: the frames from the picture kept up to the place,
   applied to the picture off the screen unseen, as many as fit in the
   turn. 1 while there are more */
static int replay(void)
{
	while (seeking) {
		const unsigned char *b;
		AVS_PKT p;
		long n = vc_get(play_pos, &b);
		if (n <= 0 || avs_next(b, (unsigned long)n, (unsigned long)n, &p) != n)
			return n == 0;	/* (n 0: not come yet; else gone: played from here) */
		if (p.type != 'V' && p.type != 'Q' && p.type != 'T' && p.type != 'E') {
			play_pos += n;	/* (the sound and the rest between the frames: passed over,
					   the sound starting at the place itself) */
			vc_playing(play_pos);
			continue;
		}
		if (p.type == 'E' || be32(p.body) >= seek_to) {
			seeking = 0;	/* (the frame at the place, or the end: played as they come) */
			break;
		}
		qf = p.type == 'Q';
		tf = p.type == 'T';
		apply(p.body + 4, off, off_stride);
		deep_dirty = 1;		/* (deep: made the screen's whole when shown) */
		play_pos += n;
		vc_playing(play_pos);
		if (tos_ms() - turn_t0 >= TURN_MS)
			return 1;
	}
	return 0;
}

/* ---- the sound (vsound.c): read from memory on a place of its own ---- */

/* the ring written from memory, as far as it has room: each 'A' packet's
   bytes after the sound's place, the other packets passed over */
static void feed_sound(void)
{
	while (vs_on()) {
		const unsigned char *b, *d;
		AVS_PKT p;
		unsigned long ms;
		long dn, n = vc_get(snd_pos, &b), took;
		if (n == 0)
			return;		/* (not come yet: the tick's silence meanwhile) */
		if (n < 0 || avs_next(b, (unsigned long)n, (unsigned long)n, &p) != n) {
			vs_close();	/* (gone from memory: on without it) */
			return;
		}
		if (p.type == 'E') {
			/* all of it written: the tick would play silence and hold the
			   clock a tenth of a second short of the last frames; the
			   200 Hz clock from where the sound stands, to the end */
			if (!snd_tail) {
				base = tos_ms() - vs_ms();
				snd_tail = 1;
			}
			return;
		}
		if (p.type == 'A' && !avs_sound(&p, &head, &ms, &d, &dn) && snd_off < dn) {
			took = vs_write(d + snd_off, dn - snd_off);
			snd_off += took;
			if (snd_off < dn)
				return;	/* (the ring full) */
		}
		snd_pos += n;
		snd_off = 0;
	}
}

/* the sound from ms, the first frame's time after a start or a jump: the
   ring opened, its place the 'A' packet that holds ms (from the oldest
   kept: the sound comes a little before its frames); 1 when it was, the
   rest (sound_go) the next turn. Without sound (none in the video,
   Settings, another program's) the 200 Hz clock */
static int sound_prepare(unsigned long ms)
{
	long pos = vc_start(), n;
	snd_tail = 0;
	snd_tried = 1;
	if (snd_dead || !head.sound || !vs_open(head.sound, (long)head.rate, ms))
		return 0;
	snd_pos = -1;
	for (;;) {
		const unsigned char *b, *d;
		AVS_PKT p;
		unsigned long t;
		long dn;
		n = vc_get(pos, &b);
		if (n <= 0 || avs_next(b, (unsigned long)n, (unsigned long)n, &p) != n)
			break;
		if (p.type == 'A' && !avs_sound(&p, &head, &t, &d, &dn)) {
			long frames = vs_frames_of(dn);
			unsigned long end = t + (unsigned long)(frames * 1000 / vs_rate());
			if (t <= ms && ms < end) {
				snd_pos = pos;
				snd_off = vs_bytes_of((long)((ms - t) * (unsigned long)vs_rate() / 1000));
				break;
			}
			if (t > ms) {
				snd_pos = pos;	/* (a gap: the sound from the next) */
				snd_off = 0;
				break;
			}
		}
		pos += n;
	}
	if (snd_pos < 0) {
		snd_pos = pos;		/* (none come yet: from where memory ends) */
		snd_off = 0;
	}
	return 1;
}

/* ...and the next turn, the ring's first fill and the DMA started (the
   two in one turn were 55 ms on a stock Falcon, over the guidelines' 50) */
static void sound_go(unsigned long ms)
{
	feed_sound();
	vs_play();
	{
		char l[80];
		snprintf(l, sizeof(l), "sound from %lu.%lu s, %d at %lu Hz", ms / 1000, ms % 1000 / 100, head.sound, head.rate);
		say(l);
	}
}

/* the video's clock: the sound's place while it plays, else the 200 Hz one */
static unsigned long clock_ms(unsigned long now)
{
	if (refill == 1)
		return refill_clock;
	return vs_playing() && !snd_tail ? vs_ms() : now - base;
}

/* the clock and the sound held while the network catches up */
static void refill_start(unsigned long now)
{
	refill_clock = clock_ms(now);
	/* with sound: no more written meanwhile, the DMA plays what is there
	   and then the tick's silence, which the sound's clock doesn't count
	   (common's snd_quiet): the clock stands by itself (2). Not vs_pause:
	   snd_pause turns the ring round, 98 KB at 16-bit stereo, 100 ms of a
	   stock Falcon's at each hold (9 Dec 2026). Without it the 200 Hz
	   clock held where it was (1) */
	refill = vs_playing() && !snd_tail ? 2 : 1;
	refill_under = vs_underruns();
	refill_at = now;
	n_refill++;
	evlog("the network behind: the video held at %lu.%lu s until %d s of it is here", refill_clock / 1000,
	      refill_clock % 1000 / 100, REFILL_HIGH / 1000);
	refill_say = 1;		/* (the info line the next turn: the AES drawing it, 55 ms on an 8 MHz ST,
				   a turn of its own as the second's; in this one it made Falcon-4's turns 170 ms) */
}

static void refill_end(unsigned long now)
{
	if (!refill)
		return;
	if (refill == 1)
		base += now - refill_at;
	else if (vs_on())
		a_under += vs_underruns() - refill_under;	/* (Auto counts the hold once: n_refill) */
	refill = 0;
	evlog("the video on after %lu ms", now - refill_at);
	refill_say = 2;
}

/* the frames kept, as far as their time has come */
static int packets(int did)
{
	unsigned long now = tos_ms();
	int shown = 0;
	if (seeking && replay())
		return 1;
	for (;;) {
		const unsigned char *b;
		AVS_PKT p;
		long n = vc_get(play_pos, &b);
		if (n == 0)
			break;
		if (n < 0 || avs_next(b, (unsigned long)n, (unsigned long)n, &p) != n) {
			fail("The video kept in memory is damaged.");
			return shown;
		}
		if (p.type == 'V' || p.type == 'Q' || p.type == 'T') {
			unsigned long ms = be32(p.body);
			unsigned long clock;
			/* (with sound: the first frame when half a second of the video
			   is here, or all that will come, so that the sound starts
			   with some written ahead, not a tick's silence at once) */
			if (!any_frame && head.sound && vs_machine() && prefs_sound() && sock >= 0 &&
			    (vc_last_ms() == VC_NONE || vc_last_ms() < ms + 500))
				break;
			if (!any_frame && !snd_tried && sound_prepare(ms))
				break;		/* (the sound started the next turn) */
			if (!any_frame) {
				any_frame = 1;
				state = PS_PLAYING;
				status_playing();
				strip_update(STRIP_ALL);
				last_second = 0;
				if (vs_on() && !vs_playing())
					sound_go(ms);
				base = tos_ms() - ms;
			}
			clock = clock_ms(now);
			if (ms > clock)
				break;		/* (not its time yet) */
			if ((shown || did) && tos_ms() - turn_t0 + frame_ms >= TURN_MS)
				break;		/* (the rest the next turn, 10 ms on: the events in between) */
			if (clock > ms + 80)
				n_late++, c_late++;
			/* (a Q stream's picture kept before each frame that clears the
			   book: a jump replays from there with the book as empty as the
			   Gateway's, every number after it put after it) */
			if ((p.type == 'Q' || p.type == 'T') && (p.flags & 2) && any_frame && last_pts)
				vc_snap_pal(play_pos, last_pts, off, off_need, pal_pkt, pal_len);
			{
				unsigned long t = tos_ms();
				show(&p);
				frame_ms = tos_ms() - t;	/* (the next frame's time guessed by this one's) */
				TM_ADD(TM_FRAMES, frame_ms);
				c_busy += frame_ms;
				c_var += frame_ms;
			}
			shown = 1;
			after_frame = 1;
			n_shown++, c_shown++;
			last_pts = ms;
			play_pos += n;
			vc_playing(play_pos);
			/* the picture kept each few seconds, for a jump back (a Q
			   stream's before its cleared frames instead, below) */
			if (p.type == 'V' && vc_snap_due(ms))
				vc_snap_pal(play_pos, ms, off, off_need, pal_pkt, pal_len);
			continue;
		}
		if (p.type == 'H') {
			/* a join reached: the new stream's size from here on; no
			   jump back before it (its pictures another size) */
			long at = play_pos;
			got_head(&p);
			vc_floor(at, join_at);
			play_size = rq_size, play_fps = rq_fps;
			joining = 0;
			a_secs = 0;	/* (Auto measures the new step) */
			a_wait0 = a_again = 0;
			evlog("Auto: joined at %lu.%lu s, %d x %d, %s a second", join_at / 1000, join_at % 1000 / 100,
			      af_w[play_size], af_h[play_size], af_fps_words[play_fps]);
			status_playing();
		} else if (p.type == 'P')
			got_palette(&p);
		play_pos += n;
		vc_playing(play_pos);
		if (p.type == 'E') {
			char t[100];
			int st = avs_end(&p, t, sizeof(t));
			if (vs_on()) {
				char l[60];
				snprintf(l, sizeof(l), "sound underruns %ld", vs_underruns());
				say(l);
			}
			vs_close();
			ended = 1;
			prefs_flush();	/* (Auto's step kept) */
			report_place(!st);	/* (a library video: watched to its end, or where it failed) */
			state = PS_ENDED;
			strip_update(STRIP_ALL);
			status(st ? t : "The end.");
			if (st)
				alert(1, "[1][%.100s][ OK ]", t);
			{
				char l[80];
				snprintf(l, sizeof(l), "frames shown %ld, late %ld", n_shown, n_late);
				say(l);
			}
			say(st ? "failed" : "ended");
			break;
		}
	}
	return shown;
}

/* the HTTP answer's head: 200, or the service's one line why */
static int header(void)
{
	long i;
	for (i = 3; i < wr; i++)
		if (ring[i - 3] == '\r' && ring[i - 2] == '\n' && ring[i - 1] == '\r' && ring[i] == '\n')
			break;
	if (i >= wr)
		return 0;
	{
		char st[60];
		long k;
		for (k = 0; k < i && k < (long)sizeof(st) - 1 && ring[k] != '\r'; k++)
			st[k] = ring[k] >= 32 ? (char)ring[k] : '?';
		st[k] = 0;
		{
			/* (and its Server line: videogate's version, which says what
			   the stream may hold, as "videogate/1.2"; an older one's 1.0) */
			char sv[32];
			long j, n = 0;
			sv[0] = 0;
			for (j = k; j + 9 < i; j++)
				if (ring[j] == '\n' && !memcmp(ring + j + 1, "Server: ", 8)) {
					for (j += 9; j < i && ring[j] != '\r' && n < (long)sizeof(sv) - 1; j++)
						sv[n++] = ring[j] >= 32 ? (char)ring[j] : '?';
					sv[n] = 0;
					break;
				}
			evlog("the Gateway answered: %s%s%s%s", st, *sv ? " (" : "", sv, *sv ? ")" : "");
		}
	}
	if (wr < 12 || memcmp(ring + 9, "200", 3)) {
		/* the service's answer: "videogate: why", once the connection ends */
		return -1;
	}
	/* (videogate 1.7's X-Video-Fit: the video ready said each second, the
	   Gateway's steps down and up by it) */
	{
		long j;
		fit_on = 0;
		for (j = 0; j + 13 < i; j++)
			if (ring[j] == '\n' && !memcmp(ring + j + 1, "X-Video-Fit: ", 13)) {
				fit_on = 1;
				break;
			}
		fit_bytes = c_bytes;
		/* (1.7's X-Video-Tracks: the sound tracks there are, the one sent first;
		   in the log, a choice of them later) */
		for (j = 0; j + 16 < i; j++)
			if (ring[j] == '\n' && !memcmp(ring + j + 1, "X-Video-Tracks: ", 16)) {
				char t[120];
				long k;
				for (k = 0; k < (long)sizeof(t) - 1 && j + 17 + k < i && ring[j + 17 + k] != '\r'; k++)
					t[k] = (char)ring[j + 17 + k];
				t[k] = 0;
				evlog("the sound tracks: %s (the first sent)", t);
				break;
			}
	}
	/* (videogate 1.5's token: the stream comes by UDP; the bytes after the
	   head, if any, are none: it all goes as datagrams) */
	udp_on = udp_was = 0;
	if (udp >= 0) {
		long j;
		for (j = 0; j + 13 < i; j++)
			if (ring[j] == '\n' && !memcmp(ring + j + 1, "X-Video-UDP: ", 13))
				break;
		if (j + 13 < i && (ur_mem || (ur_mem = (unsigned char *)malloc(UDP_WINDOW)) != 0)) {
			udp_token = strtoul((const char *)ring + j + 14, 0, 16);
			ur_init(&ur, ur_mem, UDP_WINDOW, 0);
			udp_on = udp_was = 1;
			u_since = tos_ms(), u_report = u_check = u_since;
			u_any = u_bad5 = 0;
			u_spoilt = 1, u_tick = 0, u_fill = 0, u_gap_at = 0;
			u_gap_at = u_asked_at = 0;
			u_got = u_asks = u_n = u_all_asks = u_bad = u_c_got = u_c_asks = 0;
			evlog("UDP: the stream by UDP to port %u (token %08lx)", net_udp_port(udp), udp_token);
		} else {
			if (j + 13 < i)
				udp_say("T 0\n");	/* (no memory for the window: TCP) */
			else
				evlog("UDP: the Gateway sends over TCP (older than 1.5)");
			udp_close();
		}
	}
	memmove(ring, ring + i + 1, (size_t)(wr - i - 1));
	wr -= i + 1;
	rd = 0;
	got_header = 1;
	return 1;
}

static void refused(void)
{
	char why[120];
	long i, k = 0, j;
	for (i = 3; i < wr; i++)
		if (ring[i - 3] == '\r' && ring[i - 2] == '\n' && ring[i - 1] == '\r' && ring[i] == '\n')
			break;
	for (j = i + 1; j < wr && k < (long)sizeof(why) - 1; j++) {
		char c = (char)ring[j];
		if (c == '\r' || c == '\n')
			break;
		why[k++] = c >= 32 ? c : '?';
	}
	why[k] = 0;
	if (!strncmp(why, "videogate: ", 11))
		memmove(why, why + 11, strlen(why + 11) + 1);
	if (k && strstr(why, "snd:") && vs_compact_refused()) {
		/* a Gateway older than 12-bit and Compact sound (snd=p12m, m8m): the
		   same asked again with 16-bit stereo, from the same place */
		evlog("the Gateway is older than 12-bit and Compact sound: asked again with 16-bit stereo");
		close_sock();
		start(joining);
		return;
	}
	if (why[0] >= 'a' && why[0] <= 'z')
		why[0] = (char)(why[0] - 32);
	evlog("the Gateway's reason: %s", k ? why : "(none given)");
	fail(k ? why : "The Gateway refused the video.");
}

/* the turn's reads: while the slowest lately still fits in the turn, one
   at least in a turn that did nothing else (busy 0), and never left out of
   two turns running. 1: the stream is over (player_step returns) */
/* one read of the network into the ring: what STinG (or MiNTnet) has,
   its gap since the last kept for the Performance window */
static long net_once(void)
{
	unsigned long t = tos_ms(), g = rd_last ? t - rd_last : 0;
	long n;
	if (g > rd_gap)
		rd_gap = g;
	if (g > lg_gap)
		lg_gap = g;
	n = udp_on ? udp_once() : net_read(sock, ring + wr, cap - wr);
	n_reads++;
	rd_last = tos_ms();
	TM_ADD(TM_READ, rd_last - t);
	return n;
}

/* a read between a turn's parts (after a frame drawn): STinG gives at most
   its receive window (5840 bytes) and waits for the program to take it, so
   the network's rate is that window over the time between reads; a turn's
   one read at its end held a Falcon to 33-50 KB/s, the link taking 240
   (9 Dec 2026). Nothing when one was read in the last READ_GAP ms, or where
   a read costs more than READ_CHEAP ms: a stack that does its work in the
   call (the rigs' FAKESTNG, through a serial line) doubled an 8 MHz ST's
   turns with it; STinG's own copies what its interrupt took */
#define READ_GAP 15
#define READ_CHEAP read_cheap
static void pump(void)
{
	long n;
	if (sock < 0 || wr >= cap || state == PS_PAUSED || read_ms > READ_CHEAP ||
	    (rd_last && tos_ms() - rd_last < READ_GAP))
		return;
	n = net_once();
	if (n > 0)
		wr += n, c_bytes += (unsigned long)n;
	/* (an end or an error: the turn's own read sees it) */
}

static int reading(unsigned long now, int busy)
{
	int reads = 0;
	while (wr < cap) {
		unsigned long t = tos_ms();
		long n;
		/* (a cheap read, the turn's first always: a turn without one held
		   STinG's window, 9 Dec 2026; the others while the turn has room) */
		if ((busy || reads) && !(!reads && read_ms <= READ_CHEAP) && t - now + read_ms >= TURN_MS) {
			if (!reads)
				skipped = 1;	/* (the next turn reads first) */
			break;
		}
		if (!reads)
			skipped = 0;
		reads++;
		if (fh >= 0) {
			/* a file: 16 KB a read, as the network's turns; 0 its end */
			long want = cap - wr < 16384 ? cap - wr : 16384;
			n = Fread((short)fh, want, ring + wr);
			if (n == 0)
				n = -1;
		} else
			n = net_once();
		t = tos_ms() - t;
		/* (the reads' time: the slowest lately, a slow one remembered for
		   a while) */
		read_ms = t > read_ms ? t : read_ms - (read_ms + 7) / 8;
		if (n > 0)
			wr += n, c_bytes += (unsigned long)n, c_busy += t;	/* (a call's cost: not the picture's) */
		else {
			if (n < 0) {
				close_sock();
				if (!got_header && wr) {
					refused();
					return 1;
				}
			}
			break;
		}
	}
	return 0;
}


/* ---- Direct (DESIGN.md 1; direct.c) ----

   An MP4 decoded here: each turn, what VDEC.OVL gives in the file's order
   until a picture waits for its time or the turn is spent. A picture is
   made the screen's form into the picture off the screen (tcyuv) as it
   comes, and shown at its time (to the screen as a frame from the Gateway
   is); one already late is passed over unmade, the next one made, so a
   slow machine shows fewer pictures and keeps to the sound. The sound is
   made the DMA's rate (common's resamp.c, EPlay's) and written to vsound's ring, its place
   the clock, as the Gateway's is. */

static void dv_stop(void)
{
	if (dv_is_open())
		evlog("Direct: closed; pictures shown %ld, passed over late %ld", n_shown, n_late);
	dv_close();
	free(d_pcm);
	d_pcm = 0;
	d_pcm_cap = d_pcm_n = d_pcm_at = 0;
	d_pic = 0;
}

/* the picture off the screen to the screen (show()'s, from off) */
static void dv_show(void)
{
	short mx, my, mb, d;
	if (fresh) {
		fresh = 0;
		main_redraw(&pic);
		return;
	}
	if (bytes_line() && main_whole(&pic)) {
		long bpl = bytes_line(), row = (long)pic.w * d_bpp, y;
		unsigned char *scr = Logbase() + (long)pic.y * bpl + (long)pic.x * d_bpp;
		const unsigned char *src = off;
		int hide, took;
		graf_mkstate(&mx, &my, &mb, &d);
		hide = mx >= pic.x - 16 && mx < pic.x + pic.w && my >= pic.y - 16 && my < pic.y + pic.h;
		took = aes_count() != 1 || !(mb & 1);
		if (took)
			wind_update(BEG_UPDATE);
		if (hide)
			graf_mouse(M_OFF, 0);
		for (y = 0; y < pic.h; y++, scr += bpl, src += off_stride)
			memcpy(scr, src, (size_t)row);
		if (hide)
			graf_mouse(M_ON, 0);
		if (took)
			wind_update(END_UPDATE);
	} else
		main_redraw(&pic);
}

/* a decoded picture made the screen's form in off */
static void dv_make(const VDEC_OUT *o)
{
	int y;
	unsigned char *d = off;
	for (y = 0; y < dinfo.h; y++, d += off_stride) {
		const uint8_t *py = o->plane[0] + (long)y * o->lines[0], *pu = o->plane[1] + (long)(y >> 1) * o->lines[1],
			      *pv = o->plane[2] + (long)(y >> 1) * o->lines[2];
		if (!t8)
			tc_yuv_row(tyuv, y, py, pu, pv, d, dinfo.w);
		else if (fmt == AVS_C8)
			tc8_row(t8, y, py, pu, pv, d, dinfo.w);	/* (a card's bytes: the pens as they are) */
		else {
			tc8_row(t8, y, py, pu, pv, d_row, dinfo.w);	/* (the Falcon's: made planes) */
			tc8_planes(d_row, d, head.w / 16);
		}
	}
}

/* a piece of sound into the ring, resampled; what doesn't fit waits. The
   first is opened at the place (a start's or a jump's): the frames before
   it left out, so the ring starts at its time (AAC's first piece, its
   encoder's delay, is before 0) */
static void dv_sound(const VDEC_OUT *o)
{
	long most, rate = dinfo.rate ? dinfo.rate : 1, skip = 0, n = o->frames;
	const short *pcm = o->pcm;
	if (o->ms + n * 1000L / rate <= (long)d_from)
		return;		/* (before the place: passed over) */
	d_snd_to = (unsigned long)(o->ms + n * 1000L / rate);
	if (d_snd && snd_dead)
		d_snd = 0;	/* (a DMA that didn't run: on without it) */
	if (d_snd && !vs_on()) {
		d_snd = 0;	/* (opened once, from the first piece at the place) */
		if (o->ms < (long)d_from)
			skip = ((long)d_from - o->ms) * rate / 1000;
		if (skip > n)
			skip = n;
		if (vs_open(AVS_S16S, d_rate, d_from > (unsigned long)(o->ms > 0 ? o->ms : 0) ? d_from :
			    (unsigned long)o->ms)) {
			rs_init(&d_rs, rate, d_rate);
			if (any_frame)
				vs_play();	/* (the pictures already going: the sound from now) */
		}
		pcm += skip * (dinfo.channels == 1 ? 1 : 2);
		n -= skip;
	}
	if (!vs_on() || n <= 0)
		return;
	most = rs_most(&d_rs, n);
	if (most > d_pcm_cap) {
		free(d_pcm);
		d_pcm = malloc((size_t)most * 4);
		d_pcm_cap = d_pcm ? most : 0;
		if (!d_pcm) {
			vs_close();	/* (no memory for it: on without it) */
			return;
		}
	}
	d_pcm_n = rs_run(&d_rs, pcm, n, dinfo.channels == 1 ? 1 : 2, d_pcm);
	d_pcm_at = 0;
}

/* the sound waiting written as far as the ring takes it: 1 while some waits */
static int dv_flush(void)
{
	if (d_pcm_n > d_pcm_at && vs_on()) {
		long took = vs_write((const unsigned char *)(d_pcm + d_pcm_at * 2), (d_pcm_n - d_pcm_at) * 4);
		d_pcm_at += took / 4;
	}
	if (!vs_on())
		d_pcm_n = d_pcm_at = 0;
	return d_pcm_n > d_pcm_at;
}

static int dv_start(const char *src, unsigned long from)
{
	char err[100];
	long need;
	int same, want = VDEC_PICTURES;
	const char *b;
	stop_quiet();
	if (tc_ok) {
		/* true colour: the screen's form (tcyuv) */
		if (!tyuv)
			tyuv = malloc(sizeof(*tyuv));
		if (tyuv)
			tc_yuv_init(tyuv, &tcf);
		d_bpp = tcf.bytes;
	} else {
		/* 256 colours: the family's picture pens (tcyuv8), held while
		   EVideo's window is on top, as the Gateway's (player_topped) */
		if (!t8)
			t8 = malloc(sizeof(*t8));
		if (t8)
		{
			if (fmt == AVS_F8)
				tc8_init6(t8);	/* (the cube of 216 in registers 16-231) */
			else
				tc8_init(t8);
		}
		d_bpp = 1;
	}
	if (tc_ok ? !tyuv : !t8) {
		alert(1, "[3][EVideo: not enough memory|for the video.][ OK ]");
		return 0;
	}
	if (src != dsrc)
		snprintf(dsrc, sizeof(dsrc), "%s", src);
	d_rate = vs_rate16();
	if (d_rate)
		want |= VDEC_SOUND;
	direct = 1;
	vc_reset(budget, 0);	/* (the Gateway's video kept: given back) */
	state = PS_CONNECTING;
	strip_update(STRIP_ALL);
	status("Opening the video...");
	busy_bee(1);
	if (!dv_open(dsrc, want, &dinfo, err, sizeof(err))) {
		busy_bee(0);
		state = PS_IDLE;
		strip_update(STRIP_ALL);
		status("Not played.");
		evlog("Direct: %s not opened: %s", url[0] ? "the address" : "the file", err);
		alert(1, "[1][EVideo can't play this video:|%.40s.][ OK ]", err);
		return 0;
	}
	if (from && !dv_seek((long)from))
		from = 0;
	busy_bee(0);
	evlog("Direct: %d x %d, %ld.%02ld frames a second, %ld s; sound %s %ld Hz, %d channels, at %ld Hz; vdec %s, "
	      "the screen %s", dinfo.w, dinfo.h, dinfo.fps_x100 / 100, dinfo.fps_x100 % 100, dinfo.length_ms / 1000,
	      dinfo.sound ? "" : "none", dinfo.rate, dinfo.channels, d_rate, dv_version(), tc_ok ? tc_name(&tcf) : fmt == AVS_C8 ? "256 colours, a byte a pixel (c8)" :
	      fmt == AVS_F8 ? "256 colours, the Falcon's planes, 216 of them the picture's (f8)" : "256 colours, the Falcon's planes (f6)");
	/* the head as the Gateway's would say it: the window's size, title, length */
	memset(&head, 0, sizeof(head));
	head.w = (dinfo.w + 15) & ~15;	/* (16s: the VDI's copy; the rest black) */
	head.h = dinfo.h;
	head.fps100 = (int)dinfo.fps_x100;
	head.duration_ms = (unsigned long)dinfo.length_ms;
	head.sound = dinfo.sound && d_rate ? AVS_S16S : 0;
	head.rate = (unsigned long)d_rate;
	b = url[0] ? strrchr(dsrc, '/') : strrchr(dsrc, '\\');
	snprintf(head.title, sizeof(head.title), "%s", b ? b + 1 : dsrc);
	need = (long)head.w * d_bpp * head.h;
	same = off && off_need == need && off_w == head.w && off_h == head.h;
	if (!same) {
		free(off);
		off = malloc((size_t)need);
		if (!off) {
			dv_stop();
			state = PS_IDLE;
			strip_update(STRIP_ALL);
			alert(1, "[3][EVideo: not enough memory|for the video.][ OK ]");
			return 0;
		}
		off_need = need, off_w = head.w, off_h = head.h;
		memset(off, 0, (size_t)need);
	}
	off_stride = (long)head.w * d_bpp;
	if (t8) {
		/* the pens: the cube's colours, set while on top (player_topped);
		   a row's pens past the picture's width black, its 16s whole */
		int i, c;
		free(d_row);
		d_row = malloc((size_t)head.w);
		if (!d_row) {
			dv_stop();
			state = PS_IDLE;
			strip_update(STRIP_ALL);
			alert(1, "[3][EVideo: not enough memory|for the video.][ OK ]");
			return 0;
		}
		memset(d_row, fmt == AVS_F8 ? 16 : 255, (size_t)head.w);	/* (black: the cube's) */
		if (!same && fmt == AVS_F8) {
			/* (black, register 16: plane 4 alone set, each group's fifth word) */
			long g;
			memset(off, 0, (size_t)need);
			for (g = 0; g + 16 <= need; g += 16)
				off[g + 8] = off[g + 9] = 0xff;
		} else if (!same)
			memset(off, fmt == AVS_C8 ? 255 : 0xff, (size_t)need);	/* (black: pen 255, every plane set) */
		if (fmt == AVS_F8) {
			for (i = 0; i < 216; i++)
				for (c = 0; c < 3; c++)
					pal_rgb[i][c] = tc8_rgb6[i][c];
			pal_n = 216;
			pal_first = 16;
		} else {
			for (i = 0; i < 64; i++)
				for (c = 0; c < 3; c++)
					pal_rgb[i][c] = tc8_rgb[i][c];
			pal_n = 64;
			pal_first = 0;
		}
		if (pal_held)
			player_topped(0);
		if (ours_on_top())
			player_topped(1);
	}
	have_head = 1;
	head_len = pal_len = 0;		/* (nothing to save: Save as... is the Gateway's) */
	total_ms = head.duration_ms;
	play_size = play_fps = 0;
	at_ms = last_pts = from;
	d_from = from;
	d_snd = head.sound != 0;
	d_pic = d_end = d_snd_end = 0;
	d_snd_to = 0;
	d_pcm_n = d_pcm_at = 0;
	any_frame = ended = seeking = 0;
	snd_tail = 0;
	n_shown = n_late = 0;
	d_s_shown = d_s_late = 0;
	fresh = 1;
	main_title(head.title);
	if (!same) {
		main_resize();
		main_redraw(0);
	}
	state = PS_WAITING;
	strip_update(STRIP_ALL);
	say("direct opened");
	return 1;
}

/* the sound from its own decoder, until the ring is SND_AHEAD ahead (a
   turn's share of time at most): 1 when it is, or there is no more */
#define SND_AHEAD 400
static int dv_feed(void)
{
	char err[100];
	if (d_snd_end || (!vs_on() && !d_snd)) {
		if (d_snd_end && vs_playing() && !snd_tail && !dv_flush()) {
			/* all of it written: the tick's silence would hold the clock
			   a tenth of a second short of the last pictures; the 200 Hz
			   clock from where the sound stands, to the end (the
			   Gateway's, feed_sound) */
			base = tos_ms() - vs_ms();
			snd_tail = 1;
		}
		return 1;
	}
	while (!dv_flush()) {
		VDEC_OUT o;
		unsigned long t = tos_ms();
		int r;
		if (vs_on() && vs_ahead_ms() >= SND_AHEAD)
			return 1;
		if (t - turn_t0 >= TURN_MS)
			return 0;
		r = dv_next_sound(&o, err, sizeof(err));
		vs_poll();	/* (the XBIOS's sound, the FireBee's: its tick from here too) */
		c_busy += tos_ms() - t;
		d_t_snd += tos_ms() - t;
		if (r <= 0) {
			if (r < 0)
				evlog("Direct: the sound's decoder stopped: %s", err);
			d_snd_end = 1;
			if (vs_on() && !vs_playing())
				vs_play();	/* (the little there is) */
			return 1;
		}
		if (o.kind == VDEC_PIECE)
			dv_sound(&o);
	}
	return 0;			/* (the ring full) */
}

/* a jump in the video open: both decoders to the key picture at or before
   ms, the pictures and sound before it passed over, the picture on the
   screen until the first at the place; 0 when none is open (it ended) */
static int dv_jump(unsigned long ms)
{
	if (!dv_is_open() || !dv_seek((long)ms))
		return 0;
	vs_close();		/* (the sound again from the place) */
	d_from = ms;
	d_snd = head.sound != 0;
	d_pic = d_end = d_snd_end = 0;
	d_snd_to = 0;
	d_pcm_n = d_pcm_at = 0;
	any_frame = ended = 0;
	snd_tail = 0;
	at_ms = last_pts = ms;
	state = PS_WAITING;
	strip_update(STRIP_ALL);
	{
		char l[60];
		snprintf(l, sizeof(l), "jump to %lu.%lu s", ms / 1000, ms % 1000 / 100);
		say(l);
	}
	return 1;
}

static void dv_step(void)
{
	unsigned long now = tos_ms(), t;
	char err[100];
	int did = 0, fed;
	turn_t0 = now;
	if (last_turn && now - last_turn > 300 && state == PS_PLAYING && !vs_playing())
		base += now - last_turn - 20;	/* (a menu or a dialog held the turns: the video waited) */
	last_turn = now;
	vs_poll();
	if (!dv_is_open() || state == PS_PAUSED || state == PS_IDLE || state == PS_ENDED)
		return;
	if (state == PS_PLAYING && now - last_second >= 1000) {
		last_second = now;
		second();
		{
			/* each second's time decoding the pictures, making them the
			   screen's, decoding the sound, and the pictures shown and
			   passed over: in the log (a tester's on a real CT63 or
			   FireBee says where the time goes) and to the rigs */
			char l[100];
			snprintf(l, sizeof(l), "direct: %lu pictures decoded in %lu ms, made in %lu; sound %lu ms; %ld shown, %ld late",
				 d_n_dec, d_t_pic, d_t_make, d_t_snd, n_shown - d_s_shown, n_late - d_s_late);
			evlog("%s", l);
			if (nf_on) {
				char m[110];
				snprintf(m, sizeof(m), "EVIDEO %s\n", l);
				nf_debug(m);
			}
			d_s_shown = n_shown, d_s_late = n_late;
		}
		d_n_dec = d_t_pic = d_t_make = d_t_snd = 0;
		c_busy += tos_ms() - now;
		return;
	}
	fed = dv_feed();
	for (;;) {
		VDEC_OUT o;
		int r;
		unsigned long clock;
		t = tos_ms();
		if (d_pic) {
			if (!any_frame) {
				/* (the first picture when the sound has some ahead, not a
				   tick's silence at once) */
				if (!fed && vs_on())
					break;
				any_frame = 1;
				state = PS_PLAYING;
				status("Playing.");
				strip_update(STRIP_ALL);
				last_second = 0;
				if (vs_on() && !vs_playing())
					vs_play();
				base = tos_ms() - d_pic_ms;
			}
			clock = clock_ms(tos_ms());
			if (d_pic_ms > clock)
				break;	/* (not its time yet) */
			dv_show();
			d_shown_at = tos_ms();
			c_busy += tos_ms() - t;
			n_shown++, c_shown++;
			last_pts = d_pic_ms;
			d_pic = 0;
			did = 1;
			continue;
		}
		if (d_end) {
			/* all the pictures shown: the end once the sound has played */
			if (!vs_playing() || (snd_tail && clock_ms(tos_ms()) >= d_snd_to)) {
				vs_close();
				dv_close();
				ended = 1;
				state = PS_ENDED;
				strip_update(STRIP_ALL);
				status("The end.");
				{
					char l[80];
					snprintf(l, sizeof(l), "frames shown %ld, late %ld", n_shown, n_late);
					say(l);
				}
				say("ended");
			}
			break;
		}
		if (did && tos_ms() - turn_t0 + frame_ms >= TURN_MS)
			break;		/* (the next decode the next turn: the events in between) */
		r = dv_next(&o, err, sizeof(err));
		vs_poll();	/* (the XBIOS's sound: its tick after each picture, not each turn) */
		t = tos_ms() - t;
		c_busy += t;
		d_t_pic += t;
		d_n_dec++;
		c_var += t;
		did = 1;
		if (r < 0) {
			evlog("Direct: the decoder stopped: %s", err);
			dv_stop();
			fail("The video can't be decoded further: it may be damaged.");
			return;
		}
		if (r == 0) {
			d_end = 1;
			continue;
		}
		if (o.kind != VDEC_PICTURE || o.ms < (long)d_from)
			continue;	/* (a jump: the pictures before the place, decoded unseen) */
		if (any_frame) {
			clock = clock_ms(tos_ms());
			if ((unsigned long)o.ms + 40 < clock && tos_ms() - d_shown_at < 300) {
				/* (but one made at least each 0.3 s of the clock on the
				   wall: a machine slower than the video still shows it,
				   every few pictures) */
				n_late++, c_late++;
				continue;	/* (late: passed over, the next one made) */
			}
		}
		{
			unsigned long m = tos_ms();
			dv_make(&o);
			vs_poll();
			d_t_make += tos_ms() - m;
			frame_ms = t + tos_ms() - m;	/* (a decode and its making: the next guessed by it) */
			c_busy += tos_ms() - m;
			c_var += tos_ms() - m;
		}
		d_pic = 1;
		d_pic_ms = (unsigned long)o.ms;
	}
	if (any_frame && !fed)
		dv_feed();		/* (what the turn has left, for the sound) */
}

void player_step(void)
{
	unsigned long now = tos_ms();
	if (direct) {
		dv_step();
		return;
	}
	/* (paused: no reads; the Gateway's clock waits for an Atari that doesn't read) */
	int busy = 0, owed = skipped, net = (sock >= 0 || fh >= 0) && state != PS_PAUSED;
	turn_t0 = now;
	if (sock >= 0 && udp_on)
		udp_tick(now);		/* (paused too: the reports keep the session) */
	/* (not while held for the network: refill_end moves the clock by the
	   whole hold, and a long turn within it counted twice put the clock
	   behind its start: "held at 4294967.1 s" and a hold again at once) */
	if (last_turn && now - last_turn > 300 && state == PS_PLAYING && refill != 1)
		base += now - last_turn - 20;	/* (a menu or a dialog held the turns: the video waited) */
	last_turn = now;
	/* each 10 s in the log: what came, the reads' longest gap, the frames
	   shown and late, the video ready (a real machine has no NatFeats to
	   say it: an owner's log to read, decided 10 Dec 2026) */
	if (state != PS_PLAYING && state != PS_WAITING)
		lg_at = 0;
	else if (!lg_at) {
		lg_at = now;
		lg_bytes = c_bytes, lg_shown = c_shown, lg_late = c_late, lg_gap = 0;
	} else if (now - lg_at >= 10000) {
		unsigned long dt = now - lg_at;
		long ready = any_frame && vc_last_ms() != VC_NONE && vc_last_ms() >= last_pts ?
			(long)(vc_last_ms() - last_pts) : -1;
		evlog("10 s: %lu KB/s, reads %lu ms apart at most; %lu.%lu frames a second, %lu late; "
		      "%ld ms ready", (c_bytes - lg_bytes) * 1000UL / dt / 1024, lg_gap,
		      (c_shown - lg_shown) * 10000UL / dt / 10, (c_shown - lg_shown) * 10000UL / dt % 10,
		      c_late - lg_late, ready);
		vs_log10();
		snd_short_check(now, dt);
		{
			unsigned long known = tm[TM_GEM] + tm[TM_READ] + tm[TM_FRAMES] + tm[TM_SOUND] + tm[TM_WINDOWS] +
					      tm[TM_TAKE];
			unsigned long inside = tm[TM_READ] + tm[TM_FRAMES] + tm[TM_SOUND] + tm[TM_TAKE];
			evlog("10 s time: GEM's event call %lu ms, reads %lu (%lu calls), frames %lu, sound %lu, windows %lu, "
			      "packets taken into memory %lu, the rest %lu; the longest turn %lu ms", tm[TM_GEM], tm[TM_READ], n_reads,
			      tm[TM_FRAMES], tm[TM_SOUND], tm[TM_WINDOWS], tm[TM_TAKE], dt > known ? dt - known : 0,
			      tm_turn_max);
			/* (the rest in two: the player's step whole, less the parts above, and what is
			   outside the event call, the windows and the step: the menus, the AES calls between) */
			evlog("10 s rest: the player's step %lu ms whole, its own other work %lu; outside the event call, "
			      "the windows and the step %lu", tm[TM_STEP], tm[TM_STEP] > inside ? tm[TM_STEP] - inside : 0,
			      dt > tm[TM_GEM] + tm[TM_WINDOWS] + tm[TM_STEP] ? dt - tm[TM_GEM] - tm[TM_WINDOWS] - tm[TM_STEP] : 0);
			vs_log_cost(tm[TM_SOUND]);
			evlog("10 s longest once: GEM's event call %lu ms, a read %lu, a frame %lu, the sound %lu, "
			      "windows %lu, the player's step %lu; the event call alone %lu (events %x, message %d)",
			      tm_mx[TM_GEM], tm_mx[TM_READ], tm_mx[TM_FRAMES], tm_mx[TM_SOUND], tm_mx[TM_WINDOWS], tm_mx[TM_STEP],
			      tm_evnt_mx, tm_evnt_which, tm_evnt_msg);
			tm_evnt_mx = 0;
			memset(tm, 0, sizeof(tm));
			memset(tm_mx, 0, sizeof(tm_mx));
			n_reads = 0;
			tm_turn_max = 0;
		}
		if (udp_on)
			evlog("UDP: %lu datagrams, %lu gaps asked again, %lu not ours; %ld bytes held past a gap", u_n,
			      u_all_asks, u_bad, ur_held(&ur)), u_n = u_all_asks = u_bad = 0;
		lg_at = now;
		lg_bytes = c_bytes, lg_shown = c_shown, lg_late = c_late, lg_gap = 0;
	}
	/* the second's time on the info line and the strip: a turn of its own
	   (55 ms on an 8 MHz ST, the AES drawing the info line) */
	if (a_go && state == PS_PLAYING) {
		a_go = 0;
		join();		/* (Auto's step: the new stream joined without a gap) */
		return;
	}
	if (refill_say) {
		/* (the hold for the network said on the info line, a turn of its own) */
		if (state == PS_PLAYING)
			refill_say == 1 ? status("The Gateway is fetching the video...") : status_playing();
		refill_say = 0;
		return;
	}
	if (state == PS_PLAYING && now - last_second >= 1000) {
		last_second = now;
		second();
		{
			/* (the network's fastest second, for Auto: the Gateway sends its first
			   seconds and its refills as fast as the link takes them) */
			unsigned long d = (c_bytes - a_lbytes) / 1024;
			if (a_lat && now - a_lat <= 1500 && d > a_link)
				a_link = d;	/* (a second of its own, not one across a wait or a pause) */
			a_lbytes = c_bytes, a_lat = now;
		}
		auto_second(now);
		fit_say(now);
		c_busy += tos_ms() - now;
		return;
	}
	/* the frames due and the network, in a turn no longer than TURN_MS:
	   the frames first, then the reads in what is left; a turn whose
	   frames left no room for a read, the next reads first and shows a
	   frame only where it still fits. (A stack that does its work in the
	   calls, STinG through a serial line as the rig's FAKESTNG, spends a
	   call's time on what arrived: 8 reads a turn were 400 ms on an 8 MHz
	   ST; the guidelines' Speed) */
	if (net && owed) {
		if (reading(now, 0))
			return;
		busy = 1;
	}
	if (got_header && rd < wr && state != PS_IDLE && state != PS_PAUSED) {
		unsigned long t = tos_ms();
		take();
		TM_ADD(TM_TAKE, tos_ms() - t);
		c_busy += tos_ms() - t;
		c_var += tos_ms() - t;
		pump();		/* (STinG's window taken between the frame and the rest) */
	}
	vs_poll();
	if (vs_on() && state == PS_PLAYING && refill != 2 &&
	    (now - snd_fed >= 40 || vs_ahead_ms() < 200)) {
		/* (fed each 40 ms, not each turn: half a second is written ahead,
		   and each feed costs its look at the ring and the packets) */
		unsigned long t = tos_ms();
		snd_fed = t;
		feed_sound();
		c_busy += tos_ms() - t;
		TM_ADD(TM_SOUND, tos_ms() - t);
		pump();
	}
	/* the network fallen behind: held until it has caught up */
	if (state == PS_PLAYING && any_frame && !seeking && !joining) {
		unsigned long last = vc_last_ms(), c = clock_ms(tos_ms());
		long ready;
		/* with sound, what is come of it counts too: the Gateway never leaves
		   it out but leaves out the frames late on a link that takes little
		   more than the sound, and the hold waited for frames that never
		   came (9 Dec 2026: 21 s, until paused) */
		if (vs_on() && rx_snd_ms != VC_NONE && (last == VC_NONE || rx_snd_ms > last))
			last = rx_snd_ms;
		ready = last == VC_NONE || last < c ? 0 : (long)(last - c);
		if (sock < 0)
			refill_end(tos_ms());	/* (all of it here) */
		else if (!refill && ready < REFILL_LOW)
			refill_start(tos_ms());
		else if (refill && ready >= REFILL_HIGH)
			refill_end(tos_ms());
		else if (refill && wr >= cap) {
			/* (the memory full before REFILL_HIGH came: as much as can be
			   here is. A 4 MB Falcon under NVDI keeps 387 KB, less than 2 s
			   of 480x300 in 256 colours, and the hold waited for ever, 10
			   Dec 2026) */
			evlog("the memory full with %ld ms of it here: on", ready);
			refill_end(tos_ms());
		}
	}
	if (state == PS_WAITING || state == PS_PLAYING)
		busy |= packets(busy);
	if (net && !owed && (sock >= 0 || fh >= 0) && reading(now, busy))
		return;
	if (sock >= 0 && !got_header) {
		int h = header();
		if (h <= 0)
			return;		/* (h < 0: the whole answer not here yet) */
	}
	if ((state == PS_PLAYING || state == PS_WAITING) && !seeking && play_pos >= vc_end() && rd == wr) {
		if (sock >= 0 || fh >= 0) {
			/* nothing more come and the frame's time past: the clock waits for the Gateway */
			if (state == PS_PLAYING && !refill && (!vs_playing() || snd_tail) && now - base > last_pts + 500)
				base = now - last_pts - 500;	/* (with sound its silence holds the clock) */
		} else if (!ended) {
			vs_close();
			state = PS_ENDED;
			status(file_name[0] ? "The file ends before the video does." : "The Gateway closed the connection.");
			strip_update(STRIP_ALL);
		}
	}
}

/* 1 when the Performance window may draw this turn: nothing plays, or a
   frame was just shown (its next is a frame's time away). Its parts once
   took turns a frame was due in: 19 frames late in 313 with it open, 8
   without, on Falcon-4 (decided 10 Dec 2026: 1-3 late a second on a
   Falcon) */
int player_quiet(void)
{
	int q = after_frame || state != PS_PLAYING;
	after_frame = 0;
	return q;
}

unsigned long player_wait(void)
{
	/* (while the stream comes: no wait, the AES's event call alone between
	   turns, as a turn is short and the network needs the time) */
	if ((sock >= 0 || fh >= 0 || (direct && dv_is_open())) && state != PS_PAUSED) {
		/* (the Gateway's lead here, 4 s of it or more, while playing: the AES's
		   wait a short while between turns, not none: a FireBee's 0.14 read
		   the network 400 times a second for 25 KB/s, nine tenths of its time
		   in the reads, 14 Dec 2026) */
		/* (the request sent, the Gateway not yet answering, it fetching the video:
		   the AES's wait a short while, not none: 7810 reads in 10 s went to
		   nothing on a Falcon waiting for a YouTube answer, 19 Dec 2026) */
		if (sock >= 0 && !have_head && !any_frame && state != PS_PLAYING)
			return 10;
		if (state == PS_PLAYING && sock >= 0 && !refill && !seeking && any_frame) {
			unsigned long last = vc_last_ms(), c = clock_ms(tos_ms());
			if (last != VC_NONE && last > c && last - c >= 4000)
				return 10;
		}
		return 0;
	}
	if (state == PS_PLAYING || state == PS_WAITING)
		return 10;
	return 1000;
}

/* ---- the Performance window's figures (perfwin.c) ---- */

static unsigned long ld_at, ld_busy, ld_shown, ld_late, ld_bytes;
static int ld_on;

void player_load_watch(int on)
{
	ld_on = on;
	ld_at = 0;
}

/* the Gateway's pictures in f8, every register but GEM's 16 (strip.c's pens) */
int player_full8(void)
{
	return fmt == AVS_F8;
}

static int colours(void)
{
	switch (fmt) {
	case AVS_MONO: return 2;
	case AVS_ST2: return 4;
	case AVS_ST4: return 16;
	case AVS_F6: return 64;
	case AVS_F8: return direct ? 216 : 239;
	case AVS_C8: return 64;
	}
	return 0;		/* (true colour) */
}

void player_load(PLOAD *l)
{
	unsigned long now = tos_ms(), dt = now - ld_at;
	memset(l, 0, sizeof(*l));
	l->cpu = -1;
	l->shown10 = l->ready_ms = l->kept_ms = l->read_gap = -1;
	if (state != PS_PLAYING && state != PS_PAUSED && state != PS_WAITING)
		return;
	l->on = state == PS_PAUSED ? 2 : 1;
	if (have_head) {
		l->w = head.w;
		l->h = head.h;
		l->colours = colours();
		l->fps100 = head.fps100;
	}
	l->len_ms = (long)total_ms;
	l->file = fh >= 0 || (direct && !url[0]);
	l->udp = udp_was ? (udp_on ? 1 : 2) : 0;
	l->whole = vc_whole() || (sock < 0 && fh < 0);
	/* the video ready: come ahead of the place played; its scale's most
	   the Gateway's lead, or the rest of a video all here */
	if (any_frame && vc_last_ms() != VC_NONE && vc_last_ms() >= last_pts) {
		l->ready_ms = (long)(vc_last_ms() - last_pts);
		l->ready_most = l->whole || l->file ? (long)(total_ms > last_pts ? total_ms - last_pts : 0) : ahead_ms;
	}
	/* kept: from the first place to jump back to, to the last come */
	if (vc_first_ms() != VC_NONE && vc_last_ms() != VC_NONE && vc_last_ms() >= vc_first_ms())
		l->kept_ms = (long)(vc_last_ms() - vc_first_ms());
	l->kept_bytes = vc_bytes();
	l->budget = vc_budget();
	if (!ld_at || dt < 400) {
		if (!ld_at) {	/* (figures from the next look: a second's) */
			ld_at = now;
			ld_busy = c_busy, ld_shown = c_shown, ld_late = c_late, ld_bytes = c_bytes;
		}
		return;
	}
	l->cpu = (int)((c_busy - ld_busy) * 100 / dt);
	if (l->cpu > 100)
		l->cpu = 100;
	l->shown10 = state == PS_PLAYING ? (long)((c_shown - ld_shown) * 10000UL / dt) : -1;
	l->late = (long)(c_late - ld_late);
	l->rate = (long)((c_bytes - ld_bytes) * 1000UL / dt);
	if (l->rate > rate_most && state != PS_PAUSED)
		rate_most = l->rate;
	l->rate_most = rate_most;
	l->read_gap = state == PS_PLAYING || state == PS_WAITING ? (long)rd_gap : -1;
	rd_gap = 0;
	ld_at = now;
	ld_busy = c_busy, ld_shown = c_shown, ld_late = c_late, ld_bytes = c_bytes;
}
