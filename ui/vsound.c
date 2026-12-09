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

static const struct {
	int form;		/* snd.h's: also the head's sound kind */
	long nominal;		/* the rate asked for: the machine's nearest */
	const char *what, *name;	/* the pop-up's words, videogate's snd= */
} qual[VQ_N] = {
	/* (Compact: u-law in, 16-bit stereo to the DMA) */
	{ SND_S16_STEREO, 12500, "Compact mono", "m8m" },
	{ SND_S16_STEREO, 25000, "Compact mono", "m8m" },
	{ SND_S16_STEREO, 25000, "Compact stereo", "m8s" },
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
static char q_label[VQ_N][32];
static char req[32];

static int on;				/* the ring open, the sound taken */
static volatile int playing;		/* the DMA started (the tick's) */
static long rate, bpf, lead;
static long inb;			/* the stream's bytes a frame (Compact's 1 or 2; else bpf) */
static int mu;				/* Compact: its channels (1, 2), expanded to 16-bit stereo; 0 not */
static unsigned long from;		/* the video's time at the ring's first frame */
static long silent0;			/* snd_silent at the DMA's start */
static int said_busy;
static int vol = SND_VOL_MAX;
static long gain = 32768;		/* the samples' share of the volume (Q15) */
static int form;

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
			q_rate[q] = best;
	}
	/* two choices the same here (a rate list with one near both): the first kept */
	for (q = 1; q < VQ_N; q++)
		for (i = 0; i < q; i++)
			if (q_rate[q] && q_rate[q] == q_rate[i] && qual[q].form == qual[i].form &&
			    !strcmp(qual[q].name, qual[i].name))
				q_rate[q] = 0;
	machine = q_rate[VQ_8M12] || q_rate[VQ_8S12] || q_rate[VQ_16S12];
}

/* Compact: one of its qualities */
static int compact(int q) { return q >= VQ_C1M12 && q <= VQ_C1S25; }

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
	if (q_rate[VQ_C1M12])
		return VQ_C1M12;
	if (q_rate[VQ_8M12])
		return VQ_8M12;
	for (i = 0; i < VQ_N; i++)
		if (q_rate[i])
			return i;
	return VQ_8M12;
}

static int no_compact;			/* the Gateway refused it: 16-bit stereo asked instead */

int vs_compact_asked(void)
{
	return machine && prefs_sound() && !no_compact && compact(vs_quality(prefs_quality()));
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
	q = vs_quality(prefs_quality());
	if (compact(q) && no_compact) {
		/* (an older Gateway: 16-bit stereo at the rate here) */
		q = q == VQ_C1M12 ? VQ_16S12 : VQ_16S25;
		if (!q_rate[q])
			q = vs_quality(-1) == q ? q : VQ_8M12;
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
	q = vs_quality(prefs_quality());
	if (qual[q].form == SND_S16_STEREO && q_rate[q])
		return q_rate[q];
	for (i = 0; i < 3; i++)
		if (q_rate[pref[i]])
			return q_rate[pref[i]];
	return 0;
}

/* the tick (an interrupt: memory and the DMA only): the place, and
   silence where the ring runs short */
static void tick(void)
{
	if (!playing)
		return;
	snd_update();
	snd_quiet(lead);
}

int vs_open(int kind, long r, unsigned long from_ms)
{
	long frames;
	vs_close();
	if (!machine || !kind)
		return 0;
	mu = kind == AVS_M8M ? 1 : kind == AVS_M8S ? 2 : 0;
	if (mu)
		kind = SND_S16_STEREO;	/* (u-law expanded here into the DMA's 16-bit stereo) */
	if (!(snd_formats() & kind)) {
		status("This Atari doesn't play this sound: the video plays without it.");
		return 0;
	}
	if (!snd_take()) {
		if (!said_busy)
			status("Another program has the sound: the video plays without it.");
		said_busy = 1;
		return 0;
	}
	said_busy = 0;
	form = kind;
	bpf = kind == SND_S16_STEREO ? 4 : kind == SND_S8_STEREO ? 2 : 1;
	inb = mu ? mu : bpf;
	/* two seconds' ring (128 KB at the most: ST RAM), a tenth of a second
	   the least written ahead before silence */
	frames = r * 2;
	if (frames * bpf > 131072L)
		frames = 131072L / bpf;
	if (!snd_open_raw(r, kind, frames)) {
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
	return 1;
}

void vs_close(void)
{
	if (!on)
		return;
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
long vs_bytes_frame(void) { return inb; }
long vs_rate(void) { return rate; }
long vs_underruns(void) { return on ? snd_underruns : 0; }

long vs_write(const unsigned char *d, long n)
{
	long took = 0;
	if (!on)
		return 0;
	while (n >= inb) {
		long room = snd_room(), k;
		/* (where the volume goes on the samples, half a second ahead at
		   most: a new volume heard within it, not after the whole ring) */
		if (!(snd_dma8 && !snd_dma8_interp)) {
			long most = rate / 2 - (snd_written() - snd_played());
			if (room > most)
				room = most;
		}
		unsigned char *p;
		if (room <= 0)
			break;
		p = snd_raw_ptr(&k);
		if (k > room)
			k = room;
		if (k > n / inb)
			k = n / inb;
		if (k <= 0)
			break;
		if (mu == 1) {
			/* (Compact mono: a byte's sample to both sides, a lookup each) */
			short *o = (short *)p;
			long i;
			for (i = 0; i < k; i++)
				o[2 * i] = o[2 * i + 1] = g711_ulaw[d[i]];
		} else if (mu == 2) {
			short *o = (short *)p;
			long i;
			for (i = 0; i < 2 * k; i++)
				o[i] = g711_ulaw[d[i]];
		} else
			memcpy(p, d, (size_t)(k * bpf));
		snd_scale(p, k * bpf, form, gain);
		snd_wrote(k);
		d += k * inb;
		n -= k * inb;
		took += k * inb;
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
	if (on && playing && !snd_paused())
		snd_pause();
}

int vs_resume(void)
{
	if (!on || !snd_paused())
		return 1;
	if (!snd_resume())
		return 0;
	gain = snd_set_volume(vol);
	return 1;
}

void vs_volume(int v)
{
	vol = v;
	if (on && !snd_paused())
		gain = snd_set_volume(v);	/* (what is in the ring plays at the old gain: two seconds at most) */
}

void vs_poll(void)
{
#ifdef SND_XB_ON
	if (on && snd_xb) {
		snd_poll();
		feed_poll();
	}
#endif
}
