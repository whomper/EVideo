/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vsound.c - the video's sound (vsound.h; DESIGN.md 7) on common's sound
 * layer, EPlay's (snd.h, feed.h): the Gateway sends it as this machine's
 * DMA plays it, so the ring is written as it comes, nothing converted.
 * The tick (Timer A, 250 a second; from GEM's turns where the sound is
 * the XBIOS's alone) keeps the DMA's place up to date and, where the ring
 * runs short (the network, a menu held), plays silence: the clock then
 * stands still with the sound, and the picture waits with it. The video's
 * time is the sound's place less that silence (snd_silent).
 *
 * The sound is taken (Locksnd) only while a video plays, given back at its
 * end and while paused; another program holding it means the video plays
 * without sound, said once, never retried by itself (guidelines 5.13).
 */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "tos.h"
#include "snd.h"
#include "feed.h"
#include "prefs.h"
#include "vsound.h"
#include "g711.h"
#include "avs.h"
#include "evlog.h"

static const struct {
	int form;		/* snd.h's: also the head's sound kind */
	long nominal;		/* the rate asked for: the machine's nearest */
	const char *what, *name;	/* the pop-up's words, videogate's snd= */
} qual[VQ_N] = {
	/* (12-bit and Compact: unpacked or expanded here into 16-bit stereo for the DMA) */
	{ SND_S16_STEREO, 12500, "12-bit mono", "p12m" },
	{ SND_S16_STEREO, 25000, "12-bit mono", "p12m" },
	{ SND_S16_STEREO, 25000, "12-bit stereo", "p12s" },
	{ SND_S16_STEREO, 12500, "Compact mono", "m8m" },
	{ SND_S8_MONO, 12500, "8-bit mono", "s8m" },
	{ SND_S8_MONO, 25000, "8-bit mono", "s8m" },
	{ SND_S8_STEREO, 12500, "8-bit stereo", "s8s" },
	{ SND_S8_STEREO, 25000, "8-bit stereo", "s8s" },
	{ SND_S16_STEREO, 12500, "16-bit stereo", "s16s" },
	{ SND_S16_STEREO, 25000, "16-bit stereo", "s16s" },
	{ SND_S16_STEREO, 49000, "16-bit stereo", "s16s" },
};

static int machine;			/* sound EVideo plays here */
static long q_rate[VQ_N];		/* each quality's rate here (0: not played here) */
static long q_dev[VQ_N];		/* the device's rate it plays at: q_rate, or a whole multiple of it */
static char q_label[VQ_N][32];
static char req[32];

static int on;				/* the ring open, the sound taken */
static volatile int playing;		/* the DMA started (the tick's) */
static long rate, bpf, lead;		/* (rate: the device's frames a second) */
static long srate;			/* the stream's: rate / up */
static int up = 1;			/* each stream frame made this many (the FireBee's 49 kHz alone) */
static short up_last[2];		/* the frame before this write's first (the steps from it) */
static long up_rcp;			/* 65536 / up (an up of 3: a multiply a frame, not a division a sample) */
static long ub, uf;			/* the stream's unit: its bytes and its frames (12-bit mono 3, 2) */
static int mu;				/* Compact: its channels (1, 2), expanded to 16-bit stereo; 0 not */
static int p12;				/* 12-bit: its channels (1, 2), unpacked to 16-bit stereo; 0 not */
static unsigned long from;		/* the video's time at the ring's first frame */
static long silent0;			/* snd_silent at the DMA's start */
static int said_busy;
static int vol = SND_VOL_MAX;
static long gain = 32768;		/* the samples' share of the volume (Q15) */

/* the volume put on the samples as they are unpacked, through tables made
   at each new gain (0.15, 14 Dec 2026): 12-bit and Compact had a multiply
   a sample after it (common's snd_scale), both sides of a mono frame, and
   the sound took a third of a Falcon's time at 12-bit mono, volume 8 */
static short g12[4096], gul[256];
static long g_made = -1;

static void gain_tabs(void)
{
	long i;
	if (g_made == gain)
		return;
	for (i = 0; i < 4096; i++) {
		long x = (long)(short)(i << 4) * gain >> 15;
		g12[i] = (short)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);	/* (as snd_scale: over 32768 clipped) */
	}
	for (i = 0; i < 256; i++) {
		long x = (long)g711_ulaw[i] * gain >> 15;
		gul[i] = (short)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
	}
	g_made = gain;
}
static int form;

/* ---- the log's lines on the sound (Write a log; decided 12 Dec 2026: what
   the sound did, step by step, so that a machine that stays silent tells
   which step) */
static const char *route(void)
{
	if (SND_XB)
		return "the XBIOS's sound calls alone (a FireBee's, a Milan's or a V4SA's)";
	if (snd_dma8)
		return "the STE's or TT's 8-bit DMA";
	return "the Falcon's DMA and codec";
}

/* (the XBIOS's sound alone) where the XBIOS says it plays, Buffptr's
   play pointer: -1 when it doesn't answer. Asked only from GEM's turn */
static long xb_play_ptr(void)
{
	long p[4] = { 0, 0, 0, 0 };
	if (!SND_XB || trap14_wl(141, (long)p))
		return -1;
	return p[0];
}

static long lg_written, lg_played, lg_silent, lg_under, lg_ptr = -1;
/* (the sound's cost counts, told by vs_log_cost; see the tick) */
/* (each stamp is a Supexec: only each fourth call is timed, in its parts p_*, and the 10 s figures are
   those scaled by the bytes of all the calls over those of the timed ones) */
static unsigned long c_calls, c_in, p_in, p_wr, p_unp, p_up, p_sc;
static volatile unsigned long t_ticks, t_us, t_max;

static void log_counts(const char *when)
{
	long w = snd_written(), p = snd_played();
	long ptr = playing ? xb_play_ptr() : -1;
	char x[80] = "";
	if (SND_XB && playing)
		snprintf(x, sizeof(x), "; the XBIOS plays at $%lx%s", ptr,
			 ptr < 0 ? " (no answer)" : lg_ptr < 0 ? "" : ptr == lg_ptr ? ", not moved" : ", moved");
	evlog("sound %s: %ld frames written, %ld played (%ld ms ahead), %ld silent, short %ld times%s", when,
	      w - lg_written, p - lg_played, rate && w > p ? (w - p) * 1000 / rate : 0, snd_silent - lg_silent,
	      snd_underruns - lg_under, x);
	lg_written = w, lg_played = p, lg_silent = snd_silent, lg_under = snd_underruns;
	if (ptr >= 0)
		lg_ptr = ptr;
}

void vs_log10(void)
{
	if (on)
		log_counts("in 10 s");
}

/* (the 10 s lines, after the player's time line: feed_ms is the player's own time in the sound's feed,
   everything it did: the packets looked at, vs_write; the tick's and the counts since the last) */
void vs_log_cost(unsigned long feed_ms)
{
	unsigned long n, us, mx, wr, unp, up_, sc;
	if (!on)
		return;
	n = t_ticks, us = t_us, mx = t_max;
	t_ticks = t_us = t_max = 0;
	/* (scaled from the timed calls to all of them) */
#define SCALED(x) (p_in ? (x) * (c_in >> 4) / ((p_in >> 4) + 1) : 0)
	wr = SCALED(p_wr), unp = SCALED(p_unp), up_ = SCALED(p_up), sc = SCALED(p_sc);
	evlog("sound work in 10 s: the feed %lu ms in %lu writes of %lu KB: unpacking %lu, up-sampling %lu, volume %lu, "
	      "the ring's own %lu; the packets looked at %lu",
	      feed_ms, c_calls, c_in / 1024, unp, up_, sc, wr > unp + up_ + sc ? wr - unp - up_ - sc : 0,
	      feed_ms > wr ? feed_ms - wr : 0);
	evlog("sound tick in 10 s: %lu ticks, %lu ms in them (%lu us each, the longest %lu us; other interrupts "
	      "that came meanwhile count too)", n, us / 1000, n ? us / n : 0, mx);
	c_calls = c_in = p_in = p_wr = p_unp = p_up = p_sc = 0;
}

void vs_setup(void)
{
	const char *why;
	const long *rates;
	int n, q, i, forms;
	/* (a video's sound at the Falcon's own rates alone: no external clock
	   used, and none measured at the start, 220 ms of it; common's
	   snd_take with snd_ext_use 0, 7 Dec 2026) */
	snd_ext_use = 0;
	machine = snd_init(&why);
	forms = machine ? snd_formats() : 0;	/* (none: the labels alone, greyed in Settings) */
	n = machine ? snd_rate_list(&rates) : 0;
	for (q = 0; q < VQ_N; q++) {
		long best = 0;
		if (!(forms & qual[q].form))
			continue;
		for (i = 0; i < n; i++) {
			long d = rates[i] - qual[q].nominal, bd = best - qual[q].nominal;
			if (d < 0)
				d = -d;
			if (bd < 0)
				bd = -bd;
			if (!best || d < bd)
				best = rates[i];
		}
		/* (the nearest within a fifth of the rate named: none at 49 kHz on a TT's list) */
		if (best && (best - qual[q].nominal) * 5 < qual[q].nominal && (qual[q].nominal - best) * 5 < qual[q].nominal)
			q_rate[q] = q_dev[q] = best;
		/* none: a rate a half, a third or a quarter of one played here, each
		   frame written that many times (the FireBee's sound plays 49,170 Hz
		   alone: 12,292 its quarter, 24,585 its half; 0.9 offered it none,
		   and played its videos silent, 10 Dec 2026) */
		if (!q_rate[q] && qual[q].form == SND_S16_STEREO) {
			int k;
			for (k = 2; k <= 4 && !q_rate[q]; k++)
				for (i = 0; i < n; i++) {
					long r = (rates[i] + k / 2) / k;
					if ((r - qual[q].nominal) * 5 < qual[q].nominal && (qual[q].nominal - r) * 5 < qual[q].nominal) {
						q_rate[q] = r;
						q_dev[q] = rates[i];
						break;
					}
				}
		}
	}
	/* two choices the same here (a rate list with one near both): the first kept */
	for (q = 1; q < VQ_N; q++)
		for (i = 0; i < q; i++)
			if (q_rate[q] && q_rate[q] == q_rate[i] && qual[q].form == qual[i].form &&
			    !strcmp(qual[q].name, qual[i].name))
				q_rate[q] = 0;
	machine = 0;
	for (q = 0; q < VQ_N; q++)
		machine |= q_rate[q] != 0;
	{
		long mch = get_cookie(0x5F4D4348L), sndc = get_cookie(0x5F534E44L), cf = get_cookie(0x5F43465FL);
		evlog("sound: _MCH $%lx, _SND $%lx%s; %s", mch, sndc, cf ? ", _CF_" : "",
		      machine ? route() : why ? why : "no sound EVideo plays");
		for (q = 0; q < VQ_N; q++)
			if (q_rate[q])
				evlog("sound: %s at %ld Hz offered%s", vs_label(q), q_rate[q],
				      q_dev[q] != q_rate[q] ? " (each frame made more times: the device's own rate)" : "");
	}
}

/* 12-bit or Compact: a form an older Gateway doesn't send */
static int compact(int q) { return q >= VQ_12M12 && q <= VQ_C1M12; }

int vs_machine(void) { return machine; }

/* a quality's words with its rate here, made the first time Settings asks
   (not at the start: their formatting was part of 0.4's start growing by
   two of the 5 ms steps on a stock Falcon, 7 Dec 2026) */
const char *vs_label(int q)
{
	long r, k;
	if (q < 0 || q >= VQ_N)
		return "";
	if (!q_label[q][0]) {
		r = q_rate[q] ? q_rate[q] : qual[q].nominal;
		k = (r + 50) / 100;
		if (k % 10)
			snprintf(q_label[q], sizeof(q_label[q]), "%s, %ld.%ld kHz", qual[q].what, k / 10, k % 10);
		else
			snprintf(q_label[q], sizeof(q_label[q]), "%s, %ld kHz", qual[q].what, k / 10);
	}
	return q_label[q];
}
int vs_offered(int q) { return q >= 0 && q < VQ_N && q_rate[q] != 0; }

int vs_quality(int q)
{
	int i;
	if (vs_offered(q))
		return q;
	if (q_rate[VQ_12M12])
		return VQ_12M12;
	if (q_rate[VQ_8M12])
		return VQ_8M12;
	for (i = 0; i < VQ_N; i++)
		if (q_rate[i])
			return i;
	return VQ_8M12;
}

static int no_compact;			/* the Gateway refused it: 16-bit stereo asked instead */

/* Auto sound (0.14, decided 13 Dec 2026: the picture comes before the
   sound): a quality taken down from Settings' when the network is short,
   kept while Settings' stays the same */
static int q_auto = -1, q_auto_of = -2;

static int cur_q(void)
{
	if (q_auto >= 0 && q_auto_of == prefs_quality() && prefs_sound_auto())
		return q_auto;
	return vs_quality(prefs_quality());
}

/* half-bytes a frame on the wire, by quality (p12m 1.5, p12s 3, m8m and s8m 1, s8s 2, s16s 4) */
static const unsigned char q_half[VQ_N] = { 3, 3, 6, 2, 2, 2, 4, 4, 8, 8, 8 };

static long q_bps(int q)
{
	return (long)q_half[q] * q_rate[q] / 2;
}

int vs_lower(void)
{
	int c = cur_q(), q, best = -1;
	if (!machine || !prefs_sound() || !prefs_sound_auto())
		return 0;
	for (q = 0; q < VQ_N; q++)
		if (vs_offered(q) && q_bps(q) < q_bps(c) && (best < 0 || q_bps(q) > q_bps(best)))
			best = q;
	if (best < 0)
		return 0;
	evlog("Auto sound: the network short: %s (%ld KB/s) down to %s (%ld KB/s)", vs_label(c), q_bps(c) / 1024,
	      vs_label(best), q_bps(best) / 1024);
	q_auto = best;
	q_auto_of = prefs_quality();
	return 1;
}

int vs_compact_asked(void)
{
	return machine && prefs_sound() && !no_compact && compact(cur_q());
}

int vs_compact_refused(void)
{
	int was = vs_compact_asked();
	no_compact = 1;
	return was;
}

const char *vs_request(void)
{
	int q;
	if (!machine || !prefs_sound())
		return "";
	q = cur_q();
	if (compact(q) && no_compact) {
		/* (an older Gateway: 16-bit stereo at 12.5 kHz, 49 KB/s; at
		   25 kHz its 98 KB/s took more than a Falcon's link carries,
		   and the picture's frames were all left out, 9 Dec 2026) */
		q = q_rate[VQ_16S12] ? VQ_16S12 : VQ_8M12;
	}
	snprintf(req, sizeof(req), "&snd=%s@%ld", qual[q].name, q_rate[q]);
	return req;
}

long vs_rate16(void)
{
	static const int pref[3] = { VQ_16S25, VQ_16S49, VQ_16S12 };
	int q, i;
	if (!machine || !prefs_sound())
		return 0;
	q = cur_q();
	if (qual[q].form == SND_S16_STEREO && q_rate[q])
		return q_rate[q];
	for (i = 0; i < 3; i++)
		if (q_rate[pref[i]])
			return q_rate[pref[i]];
	return 0;
}

/* the sound's cost, told in the log each 10 s (1.0, 19 Dec 2026: a real Falcon spent
   a fifth to a third of its time on the sound, the emulated one 9%; where it goes, part by
   part): the feed's calls and, in ms, the unpacking, the up-sampling (the FireBee's), the
   volume (snd_scale), the rest of vs_write (the ring), and the tick's own time in
   microseconds from Timer A's count (feed_us) */

/* the tick (an interrupt: memory and the DMA only): the place, and
   silence where the ring runs short */
static void tick(void)
{
	long us;
	feed_t0();
	if (playing) {
		snd_update();
		snd_quiet(lead);
	}
	us = feed_us();
	if (us < 0)
		us = 0;
	t_ticks++;
	t_us += (unsigned long)us;
	if ((unsigned long)us > t_max)
		t_max = (unsigned long)us;
}

int vs_open(int kind, long r, unsigned long from_ms)
{
	long frames;
	vs_close();
	if (!machine || !kind)
		return 0;
	mu = kind == AVS_M8M ? 1 : kind == AVS_M8S ? 2 : 0;
	p12 = kind == AVS_P12M ? 1 : kind == AVS_P12S ? 2 : 0;
	if (mu || p12)
		kind = SND_S16_STEREO;	/* (expanded or unpacked here into the DMA's 16-bit stereo) */
	if (!(snd_formats() & kind)) {
		evlog("sound: the stream's kind %d isn't one this machine plays (its forms $%x)", kind, snd_formats());
		status("This Atari doesn't play this sound: the video plays without it.");
		return 0;
	}
	if (!snd_take()) {
		evlog("sound: Locksnd refused: another program has the sound system");
		if (!said_busy)
			status("Another program has the sound: the video plays without it.");
		said_busy = 1;
		return 0;
	}
	said_busy = 0;
	form = kind;
	bpf = kind == SND_S16_STEREO ? 4 : kind == SND_S8_STEREO ? 2 : 1;
	ub = p12 ? 3 : mu ? mu : bpf;
	uf = p12 == 1 ? 2 : 1;
	/* two seconds' ring (128 KB at the most: ST RAM), a tenth of a second
	   the least written ahead before silence */
	/* (the device's rate: the stream's, or the multiple it was offered at) */
	{
		int q;
		long dev = r;
		for (q = 0; q < VQ_N; q++)
			if (q_rate[q] == r && q_dev[q] != r && qual[q].form == SND_S16_STEREO)
				dev = q_dev[q];
		up = (int)((dev + r / 2) / r);
		if (up < 1)
			up = 1;
		srate = r;
		r = dev;
		up_last[0] = up_last[1] = 0;
		up_rcp = 65536L / up;
	}
	frames = r * 2;
	if (frames * bpf > 131072L)
		frames = 131072L / bpf;
	if (!snd_open_raw(r, kind, frames)) {
		evlog("sound: the ring of %ld frames at %ld Hz couldn't be opened (ST RAM, or the rate)", frames, r);
		snd_give();
		status("No sound: not enough ST RAM for it, or a rate this Atari doesn't play.");
		return 0;
	}
	rate = r;
	lead = r / 10;
	from = from_ms;
	playing = 0;
	on = 1;
	gain = snd_set_volume(vol);	/* (the sound taken: the hardware's share now) */
	feed_on(tick, 250);
	evlog("sound: opened through %s: the stream %ld Hz%s, the device %ld Hz%s, a ring of %ld frames "
	      "(%ld ms), the volume %d of %d (the samples' gain %ld of 32768)", route(), srate,
	      p12 ? " 12-bit" : mu ? " Compact" : "", rate, up > 1 ? " (each frame written more times)" : "",
	      snd_ring_frames(), snd_ring_frames() * 1000 / rate, vol, SND_VOL_MAX, gain);
	lg_written = lg_played = 0, lg_silent = snd_silent, lg_under = snd_underruns, lg_ptr = -1;
	return 1;
}

void vs_close(void)
{
	if (!on)
		return;
	log_counts("at its close");
	playing = 0;
	feed_off();
	snd_close();
	snd_give();
	on = 0;
}

void vs_exit(void)
{
	vs_close();
	if (machine)
		snd_exit();
}

int vs_on(void) { return on; }
int vs_playing(void) { return on && playing; }
long vs_frames_of(long bytes) { return ub ? bytes / ub * uf : 0; }
long vs_bytes_of(long frames) { return frames / uf * ub; }
long vs_rate(void) { return srate; }	/* (the stream's: the player's frames are its) */
long vs_underruns(void) { return on ? snd_underruns : 0; }

long vs_write(const unsigned char *d, long n)
{
	long took = 0;
	unsigned long s0 = 0, s1 = 0, s2 = 0;
	int probe;
	if (!on)
		return 0;
	probe = (c_calls++ & 3) == 0;
	if (probe)
		s0 = tos_ms();
	while (n >= ub) {
		long room = snd_room(), k;
		/* (where the volume goes on the samples, half a second ahead at
		   most: a new volume heard within it, not after the whole ring) */
		if (!(snd_dma8 && !snd_dma8_interp)) {
			/* (the XBIOS's sound alone, the FireBee's: its tick in GEM's
			   turns, no interrupt, and the volume the codec's: two seconds
			   ahead, the turns' gaps covered; half a second gave a FireBee
			   build 48 underruns in 20 s in Hatari, 10 Dec 2026) */
			long most = (SND_XB ? rate * 2 : rate / 2) - (snd_written() - snd_played());
			if (room > most)
				room = most;
		}
		unsigned char *p;
		if (room <= 0)
			break;
		p = snd_raw_ptr(&k);
		if (k > room)
			k = room;
		k /= up;		/* (the stream's frames: each written up times) */
		if (k > n / ub * uf)
			k = n / ub * uf;
		k -= k % uf;		/* (whole units: 12-bit mono's pairs) */
		if (k <= 0)
			break;
		if (probe)
			s1 = tos_ms();
		if (mu || p12)
			gain_tabs();
		if (mu == 1) {
			/* (Compact mono: a byte's sample to both sides, a lookup each,
			   the volume in the table; one long a sample, not two words:
			   fewer instructions on the 68030's slow ST-RAM writes) */
			unsigned long *o = (unsigned long *)p;
			long i;
			for (i = 0; i < k; i++) {
				unsigned long v = (unsigned short)gul[d[i]];
				o[i] = v << 16 | v;
			}
		} else if (mu == 2) {
			unsigned long *o = (unsigned long *)p;
			const unsigned char *b = d;
			long i;
			for (i = 0; i < k; i++, b += 2)
				o[i] = (unsigned long)(unsigned short)gul[b[0]] << 16 | (unsigned short)gul[b[1]];
		} else if (p12) {
			/* (12-bit: three bytes, two samples, the first's 12 bits then the
			   second's; each a lookup in the table that has the volume on it;
			   longs written, a left-right pair each: mono a pair of the one
			   sample twice, stereo one long) */
			unsigned long *o = (unsigned long *)p;
			const unsigned char *b = d;
			long i, n3 = p12 == 1 ? k / 2 : k;	/* (three-byte units) */
			if (p12 == 1) {
				for (i = 0; i < n3; i++, b += 3) {
					unsigned long a = (unsigned short)g12[b[0] << 4 | b[1] >> 4];
					unsigned long c = (unsigned short)g12[(b[1] & 0x0f) << 8 | b[2]];
					o[2 * i] = a << 16 | a;
					o[2 * i + 1] = c << 16 | c;
				}
			} else {
				for (i = 0; i < n3; i++, b += 3) {
					unsigned long a = (unsigned short)g12[b[0] << 4 | b[1] >> 4];
					unsigned long c = (unsigned short)g12[(b[1] & 0x0f) << 8 | b[2]];
					o[i] = a << 16 | c;
				}
			}
		} else
			memcpy(p, d, (size_t)(k * bpf));
		if (probe) {
			s2 = tos_ms();
			p_unp += s2 - s1;
		}
		if (up > 1) {
			/* (each frame made up frames, in steps from the one before
			   it to it: a straight line, not a staircase, whose edges
			   were heard as a hiss; from the last back, in place: frame
			   i's own and i-1 read before i*up's are written) */
			short *f = (short *)p, l0 = up_last[0], r0 = up_last[1];
			long i;
			int j;
			up_last[0] = f[2 * (k - 1)], up_last[1] = f[2 * (k - 1) + 1];
			for (i = k - 1; i >= 0; i--) {
				short l1 = f[2 * i], r1 = f[2 * i + 1];
				short lp = i ? f[2 * (i - 1)] : l0, rp = i ? f[2 * (i - 1) + 1] : r0;
				/* (a step a frame: shifts for 2 and 4, one multiply by
				   up_rcp else; no division a sample, a library call on a
				   68000 that put 178 underruns in 20 s) */
				long dl = l1 - lp, dr = r1 - rp, sl, sr, vl = (long)lp << 8, vr = (long)rp << 8;
				short *o = f + 2 * i * up;
				if (up == 2)
					sl = dl << 7, sr = dr << 7;
				else if (up == 4)
					sl = dl << 6, sr = dr << 6;
				else
					sl = (dl * up_rcp) >> 8, sr = (dr * up_rcp) >> 8;
				for (j = 0; j < up - 1; j++) {
					vl += sl, vr += sr;
					o[2 * j] = (short)(vl >> 8);
					o[2 * j + 1] = (short)(vr >> 8);
				}
				o[2 * j] = l1, o[2 * j + 1] = r1;	/* (the last exact) */
			}
			if (probe)
				p_up += tos_ms() - s2;
		}
		if (!mu && !p12) {
			if (probe)
				s2 = tos_ms();
			snd_scale(p, k * up * bpf, form, gain);	/* (12-bit and Compact have it already) */
			if (probe)
				p_sc += tos_ms() - s2;
		}
		snd_wrote(k * up);
		d += k / uf * ub;
		n -= k / uf * ub;
		took += k / uf * ub;
	}
	c_in += (unsigned long)took;
	if (probe) {
		p_wr += tos_ms() - s0;
		p_in += (unsigned long)took;
	}
	return took;
}

void vs_play(void)
{
	if (!on || playing)
		return;
	silent0 = snd_silent;
	snd_play();
	playing = 1;
	evlog("sound: playing from %lu.%lu s, %ld ms written ahead%s", from / 1000, from % 1000 / 100,
	      rate ? (snd_written() - snd_played()) * 1000 / rate : 0, SND_XB ? "" : "");
	if (SND_XB)
		lg_ptr = xb_play_ptr(), evlog("sound: the XBIOS plays at $%lx at the start", lg_ptr);
}

unsigned long vs_ms(void)
{
	long f;
	if (!on || !playing)
		return from;
	f = snd_played() - (snd_silent - silent0);
	if (f < 0)
		f = 0;
	return from + (unsigned long)(f / rate) * 1000UL + (unsigned long)(f % rate * 1000 / rate);
}

long vs_ahead_ms(void)
{
	long a;
	if (!on)
		return 0;
	a = snd_written() - snd_played();
	return a > 0 ? a * 1000 / rate : 0;
}

void vs_pause(void)
{
	if (on && playing && !snd_paused()) {
		snd_pause();
		log_counts("paused");
	}
}

int vs_resume(void)
{
	if (!on || !snd_paused())
		return 1;
	if (!snd_resume()) {
		evlog("sound: not taken again on resuming: another program has it");
		return 0;
	}
	gain = snd_set_volume(vol);
	evlog("sound: resumed, the volume %d (gain %ld)", vol, gain);
	return 1;
}

void vs_volume(int v)
{
	vol = v;
	if (on && !snd_paused()) {
		gain = snd_set_volume(v);	/* (what is in the ring plays at the old gain: two seconds at most) */
		evlog("sound: the volume %d of %d (the samples' gain %ld of 32768)", v, SND_VOL_MAX, gain);
	}
}

void vs_poll(void)
{
	/* (the XBIOS's sound alone, a Milan's or the FireBee's: GEM's turn runs
	   the tick. SND_XB is 1 in the FireBee's edition, which has no
	   SND_XB_ON: 0.9 left this out there, and wrote no sound, 10 Dec 2026) */
#if defined(SND_XB_ONLY) || defined(SND_XB_ON)
	if (on && SND_XB) {
		snd_poll();
		feed_poll();
	}
#endif
}
