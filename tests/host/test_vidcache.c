/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * test_vidcache.c - src/vidcache.c on the build machine under ASan and
 * UBSan, with malloc as its memory: packets kept and read back in order
 * across chunks, a packet larger than a chunk, the budget (the oldest
 * chunk before the place played goes, nothing after it), the pictures
 * kept and found for a jump, the stream's start as a place to jump to
 * while it is here, a memory that runs out, the whole video.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vidcache.h"

static int fails, checks;
static long live, fail_after = -1;

static void check(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

static void *my_alloc(long n)
{
	long *p;
	if (fail_after == 0)
		return 0;
	if (fail_after > 0)
		fail_after--;
	p = malloc((size_t)n + sizeof(long));
	if (!p)
		return 0;
	*p = n;
	live += n;
	return p + 1;
}

static void my_release(void *q)
{
	long *p = (long *)q - 1;
	live -= *p;
	free(p);
}

/* a 'V' packet of n bytes in all, its time ms, its body filled with seed */
static long frame(unsigned char *b, long n, unsigned long ms, int seed)
{
	long body = n - 8, i;
	b[0] = 'V', b[1] = 0, b[2] = b[3] = 0;
	b[4] = (unsigned char)(body >> 24), b[5] = (unsigned char)(body >> 16);
	b[6] = (unsigned char)(body >> 8), b[7] = (unsigned char)body;
	b[8] = (unsigned char)(ms >> 24), b[9] = (unsigned char)(ms >> 16);
	b[10] = (unsigned char)(ms >> 8), b[11] = (unsigned char)ms;
	for (i = 12; i < n; i++)
		b[i] = (unsigned char)(seed + i);
	return n;
}

static unsigned long ms_of(const unsigned char *p)
{
	return (unsigned long)p[8] << 24 | (unsigned long)p[9] << 16 | (unsigned long)p[10] << 8 | p[11];
}

static unsigned char buf[300000];

static void test_order(void)
{
	long pos = 0, n;
	int i, ok = 1;
	vc_reset(4L << 20, 0);
	/* 200 frames of 3000 bytes, 80 ms apart: across ten chunks */
	for (i = 0; i < 200; i++) {
		frame(buf, 3000, (unsigned long)i * 80, i);
		if (vc_put(buf, 3000, (unsigned long)i * 80))
			ok = 0;
	}
	check(ok && vc_end() == 600000L, "200 frames of 3000 bytes put");
	check(vc_bytes() == 10 * VC_CHUNK, "in ten chunks of 64 KB (21 frames each)");
	for (i = 0; i < 200; i++) {
		const unsigned char *p;
		n = vc_get(pos, &p);
		if (n != 3000 || ms_of(p) != (unsigned long)i * 80 || p[100] != (unsigned char)(i + 100)) {
			ok = 0;
			break;
		}
		pos += n;
	}
	check(ok, "read back in order, each whole and as it was");
	{
		const unsigned char *p;
		check(vc_get(pos, &p) == 0, "after the last: nothing yet (0)");
		check(vc_get(1, &p) == -1, "a position inside a packet's chunk end checked: -1 or a bad size");
	}
	check(vc_last_ms() == 199 * 80 && vc_first_ms() == 0, "the times: 0 to 15920");
}

static void test_big(void)
{
	const unsigned char *p;
	long n;
	vc_reset(4L << 20, 0);
	frame(buf, 1000, 0, 1);
	vc_put(buf, 1000, 0);
	frame(buf, 128008, 80, 2);	/* (a whole true-colour picture: 320 x 200 x 2) */
	check(vc_put(buf, 128008, 80) == 0, "a packet larger than a chunk: put");
	n = vc_get(1000, &p);
	check(n == 128008 && ms_of(p) == 80 && p[128000] == (unsigned char)(2 + 128000), "and read back whole, contiguous");
	check(vc_bytes() == VC_CHUNK + 128008, "in a chunk of its own size");
}

static void test_budget(void)
{
	long pos = 0, n;
	int i, put = 0;
	const unsigned char *p;
	vc_reset(4 * VC_CHUNK, 0);
	/* the place played at 0: nothing can go, so the fifth chunk is refused */
	for (i = 0; i < 200; i++) {
		frame(buf, 3000, (unsigned long)i * 80, i);
		if (vc_put(buf, 3000, (unsigned long)i * 80))
			break;
		put++;
	}
	check(put == 4 * 21, "with 4 chunks' budget and nothing played: 84 frames, then no room");
	check(vc_bytes() <= vc_budget(), "never over the budget");
	/* play 30 frames: the first chunk (21) is behind, and goes for the next */
	for (i = 0; i < 30; i++)
		pos += vc_get(pos, &p);
	vc_playing(pos);
	frame(buf, 3000, (unsigned long)put * 80, put);
	check(vc_put(buf, 3000, (unsigned long)put * 80) == 0, "played past the first chunk: room again");
	check(vc_start() == 21 * 3000L, "the oldest chunk gone (the start at frame 21)");
	n = vc_get(0, &p);
	check(n == -1, "a position gone: -1");
	check(vc_first_ms() == VC_NONE, "the start gone and no picture kept: nowhere earlier to jump to");
	check(vc_get(pos, &p) == 3000 && ms_of(p) == 30 * 80, "the place played still there");
}

/* a 1 MB ST: two chunks' budget and no memory for a third; the stream
   goes through, each chunk played made the next in its memory */
static void test_reuse(void)
{
	long pos = 0, n;
	int i, put = 0, got = 0, bad = 0;
	const unsigned char *p;
	vc_reset(2 * VC_CHUNK, 0);
	fail_after = 2;
	for (i = 0; i < 300; i++) {
		frame(buf, 3000, (unsigned long)i * 80, i);
		while (vc_put(buf, 3000, (unsigned long)i * 80)) {
			/* (no room: play what is here, as the player does) */
			n = vc_get(pos, &p);
			if (n <= 0) {
				bad = 1;
				break;
			}
			if (ms_of(p) != (unsigned long)got * 80)
				bad = 1;
			pos += n;
			got++;
			vc_playing(pos);
		}
		if (bad)
			break;
		put++;
	}
	while ((n = vc_get(pos, &p)) > 0) {
		if (ms_of(p) != (unsigned long)got * 80)
			bad = 1;
		pos += n;
		got++;
	}
	check(!bad && put == 300 && got == 300, "two chunks and no more memory: all 300 frames put and played in order");
	check(live <= 2 * (VC_CHUNK + (long)sizeof(long)), "never more than the two chunks taken");
	fail_after = -1;
	vc_free();
}

static void test_snaps(void)
{
	long pos = 0, at_pos;
	unsigned long at;
	const unsigned char *pic;
	unsigned char picture[1000];
	int i;
	vc_reset(8L << 20, 0);
	for (i = 0; i < 400; i++) {	/* 32 s at 12.5 a second */
		frame(buf, 2000, (unsigned long)i * 80, i);
		vc_put(buf, 2000, (unsigned long)i * 80);
	}
	/* played to 20 s: a picture each 5 s */
	for (i = 0; i < 250; i++) {
		const unsigned char *p;
		unsigned long ms;
		pos += vc_get(pos, &p);
		ms = ms_of(p);
		if (vc_snap_due(ms)) {
			memset(picture, (int)(ms / 1000), sizeof(picture));
			vc_snap(pos, ms, picture, sizeof(picture));
		}
	}
	vc_playing(pos);
	/* (the pictures at 0, 5.04, 10.08 and 15.12 s: the first frame 5 s
	   after the last picture) */
	check(vc_find(12000, &at_pos, &at, &pic) == 0 && at == 10080 && pic && pic[0] == 10 && at_pos == 127 * 2000L,
	      "a jump to 12 s: the picture at 10.08 s, the frame after it next");
	check(vc_find(3000, &at_pos, &at, &pic) == 0 && at == 0 && pic && pic[0] == 0,
	      "a jump to 3 s: the picture at 0 s");
	check(vc_find(30000, &at_pos, &at, &pic) == 0 && at == 15120, "a jump ahead, to 30 s, come but not played: from 15.12 s");
	check(vc_find(40000, &at_pos, &at, &pic) == -1, "past what has come (40 s): -1");
	/* played again after a jump back to 5 s: the pictures stay one each 5 s */
	{
		long q = 64 * 2000L;	/* (the frame after 5.04 s's) */
		int before = 0, j;
		unsigned long t;
		for (t = 0; t <= 15120; t += 5040)
			before += vc_find(t, &at_pos, &at, &pic) == 0 && at == t;
		for (j = 0; j < 100; j++) {
			const unsigned char *p;
			unsigned long ms;
			q += vc_get(q, &p);
			ms = ms_of(p);
			if (vc_snap_due(ms)) {
				memset(picture, (int)(ms / 1000), sizeof(picture));
				vc_snap(q, ms, picture, sizeof(picture));
			}
		}
		check(before == 4 && vc_find(9000, &at_pos, &at, &pic) == 0 && at == 5040 &&
		      vc_find(11000, &at_pos, &at, &pic) == 0 && at == 10080 && vc_bytes() == 13 * VC_CHUNK + 4 * 1000L,
		      "played again from 5 s: the same four pictures, none more");
	}
	/* the start: its first frame is whole, a place to jump to while it is here */
	vc_reset(8L << 20, 0);
	frame(buf, 2000, 0, 0);
	vc_put(buf, 2000, 0);
	frame(buf, 2000, 80, 1);
	vc_put(buf, 2000, 80);
	check(vc_find(40, &at_pos, &at, &pic) == 0 && at_pos == 0 && !pic && at == 0,
	      "no picture kept: the start (its first frame whole)");
	vc_reset(8L << 20, 30000);
	frame(buf, 2000, 30000, 0);
	vc_put(buf, 2000, 30000);
	check(vc_find(29000, &at_pos, &at, &pic) == -1 && vc_find(30000, &at_pos, &at, &pic) == 0 && at == 30000,
	      "a stream from 30 s: nothing before it, its start at 30 s");
}

static void test_memory(void)
{
	int i, put = 0, r = 0;
	vc_reset(8L << 20, 0);
	fail_after = 3;		/* three chunks, then no memory */
	for (i = 0; i < 200; i++) {
		frame(buf, 3000, (unsigned long)i * 80, i);
		if ((r = vc_put(buf, 3000, (unsigned long)i * 80)) != 0)
			break;
		put++;
	}
	check(put == 63 && r == -1, "the memory runs out after three chunks: 63 frames, then no room yet (-1)");
	/* no memory for even the first chunk (a 1 MB ST): -2, not a wait for ever */
	vc_reset(8L << 20, 0);
	fail_after = 0;
	frame(buf, 3000, 0, 0);
	check(vc_put(buf, 3000, 0) == -2, "nothing kept and no memory: -2 (never room)");
	fail_after = -1;
	vc_free();
	check(live == 0, "vc_free gives all of it back");
}

/* a join: the stream from a place on another (Auto's change); before it
   nowhere to jump to, from it a jump to the join itself */
static void test_floor(void)
{
	long pos = 0, n, join;
	int i;
	unsigned long at;
	const unsigned char *pic, *p;
	unsigned char k[16];
	vc_reset(8L << 20, 0);
	for (i = 0; i < 50; i++) {
		frame(buf, 2000, (unsigned long)i * 80, i);
		vc_put(buf, 2000, (unsigned long)i * 80);
		if (i == 20)
			vc_snap(vc_end(), (unsigned long)i * 80, k, sizeof(k));
	}
	join = vc_end();
	for (i = 50; i < 80; i++) {
		frame(buf, 2000, (unsigned long)i * 80, i);
		vc_put(buf, 2000, (unsigned long)i * 80);
	}
	check(vc_find(30 * 80, &pos, &at, &pic) == 0 && pic, "before the join: a picture kept, a place to jump to");
	vc_floor(join, 50 * 80);
	check(vc_find(30 * 80, &pos, &at, &pic) != 0, "after the join: a place before it is none");
	check(vc_find(60 * 80, &pos, &at, &pic) == 0 && pos == join && at == 50 * 80 && !pic,
	      "after the join: a place after it plays from the join itself, its picture blank");
	check(vc_first_ms() == 50 * 80, "the first place to jump to: the join's");
	check(!vc_whole(), "a video joined isn't whole");
	n = vc_get(join, &p);
	check(n == 2000 && ms_of(p) == 50 * 80, "the join's packet read as it was put");
	vc_free();
}

static void test_pal(void)
{
	unsigned char pic[16], pal[20], *buf = malloc(2000);
	long pos, pn = 0;
	unsigned long at;
	const unsigned char *pp, *pc;
	int i;
	memset(pic, 7, sizeof(pic));
	memset(pal, 9, sizeof(pal));
	vc_reset(8L << 20, 0);
	for (i = 0; i < 30; i++) {
		frame(buf, 2000, (unsigned long)i * 80, i);
		vc_put(buf, 2000, (unsigned long)i * 80);
		if (i == 10)
			vc_snap_pal(vc_end(), (unsigned long)i * 80, pic, sizeof(pic), pal, sizeof(pal));
		if (i == 20)
			vc_snap(vc_end(), (unsigned long)i * 80, pic, sizeof(pic));
	}
	check(vc_find(15 * 80, &pos, &at, &pc) == 0 && at == 10 * 80 && pc, "a picture kept with its palette is found");
	pp = vc_pal(pc, &pn);
	check(pp && pn == (long)sizeof(pal) && pp[0] == 9 && pp[19] == 9 && pc[15] == 7,
	      "its palette, after the picture, is as it was kept");
	check(vc_find(25 * 80, &pos, &at, &pc) == 0 && at == 20 * 80 && !vc_pal(pc, &pn) && pn == 0,
	      "a picture kept without one has none");
	check(!vc_pal(0, &pn) && pn == 0, "no picture, no palette");
	vc_free();
	free(buf);
}

static void test_whole(void)
{
	unsigned char e[16] = { 'E', 0, 0, 0, 0, 0, 0, 8, 0, 0, 'T', 'h', 'e', ' ', 'e', 'n' };
	vc_reset(8L << 20, 0);
	frame(buf, 2000, 0, 0);
	vc_put(buf, 2000, 0);
	check(!vc_whole(), "not whole before its end");
	vc_put(e, 16, VC_NONE);
	vc_ended();
	check(vc_whole(), "from 0 to its end packet: whole");
	vc_reset(8L << 20, 5000);
	frame(buf, 2000, 5000, 0);
	vc_put(buf, 2000, 5000);
	vc_put(e, 16, VC_NONE);
	vc_ended();
	check(!vc_whole(), "a stream from 5 s to its end: not the whole video");
}

int main(void)
{
	vc_setup(my_alloc, my_release);
	test_order();
	test_big();
	test_budget();
	test_reuse();
	test_snaps();
	test_memory();
	test_pal();
	test_whole();
	test_floor();
	vc_free();
	check(live == 0, "nothing left at the end");
	printf("vidcache: %s, %d of %d checks\n", fails ? "FAILED" : "all passed", checks - fails, checks);
	return fails ? 1 : 0;
}
