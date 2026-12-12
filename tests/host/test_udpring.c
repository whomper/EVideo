/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * test_udpring.c - src/udpring.c under ASan: a stream cut into pieces and
 * put in any order, again, overlapping, past the window; what is taken
 * must be the stream, byte for byte, and the gap what is missing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "udpring.h"

static int fails;
#define CHECK(c, ...) do { if (c) printf("ok   "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

static unsigned char stream[400000];
static unsigned char out[400000];
static unsigned char win[65536];

static unsigned rnd(void)
{
	static unsigned s = 12345;
	s = s * 1103515245u + 12345u;
	return s >> 8;
}

/* the stream in pieces of up to 1456 (some shorter), sent with losses and
   swaps, the lost asked again after; taken as a player takes, a little at
   a time: all of it must come out right */
static int run(long total, int drop, int swap, int dup, long take_most)
{
	UDPR r;
	long sent = 0, taken = 0, k;
	int rounds = 0;
	unsigned long gap_off;
	ur_init(&r, win, sizeof(win), 0);
	while (taken < total && rounds < 100000) {
		rounds++;
		/* the sender: no further than the window past what was taken */
		if (sent < total && sent - taken < (long)sizeof(win) - 1456) {
			long n = 1 + (long)(rnd() % 1456), n2;
			if (n > total - sent)
				n = total - sent;
			n2 = n;
			if (drop && rnd() % drop == 0) {
				/* (lost) */
			} else if (swap && rnd() % swap == 0 && sent + n < total) {
				/* the next piece first, then this one */
				long m = 1 + (long)(rnd() % 1456);
				if (m > total - sent - n)
					m = total - sent - n;
				ur_put(&r, (unsigned long)(sent + n), stream + sent + n, m);
				ur_put(&r, (unsigned long)sent, stream + sent, n);
				n2 = n + m;
			} else
				ur_put(&r, (unsigned long)sent, stream + sent, n);
			if (dup && rnd() % dup == 0)
				ur_put(&r, (unsigned long)sent, stream + sent, n);	/* (again) */
			sent += n2;
		}
		/* the player: a little */
		k = ur_take(&r, out + taken, 1 + (long)(rnd() % (unsigned)take_most));
		taken += k;
		/* a gap: its bytes sent again, as the Gateway does when asked (N off len) */
		if (!k) {
			long g = ur_gap(&r, &gap_off), j;
			if (!g && sent >= total && taken < total)
				g = (long)(sent - (long)gap_off);	/* (the tail's losses: nothing held past them) */
			for (j = 0; j < g; j += 1456)
				ur_put(&r, gap_off + (unsigned long)j, stream + gap_off + j, g - j < 1456 ? g - j : 1456);
		}
	}
	return taken == total && !memcmp(out, stream, (size_t)total);
}

int main(void)
{
	UDPR r;
	unsigned char b[16];
	unsigned long off;
	long i;
	for (i = 0; i < (long)sizeof(stream); i++)
		stream[i] = (unsigned char)(i * 7 + (i >> 9));
	/* the simple cases */
	ur_init(&r, win, 16, 100);
	CHECK(ur_put(&r, 104, (const unsigned char *)"EFGH", 4) == 0 && ur_take(&r, b, 16) == 0 &&
	      ur_gap(&r, &off) == 4 && off == 100, "a piece past a gap: held, nothing to take, the gap 4 at 100");
	CHECK(ur_put(&r, 100, (const unsigned char *)"ABCD", 4) == 0 && ur_take(&r, b, 16) == 8 &&
	      !memcmp(b, "ABCDEFGH", 8) && r.next == 108 && r.np == 0, "the gap filled: ABCDEFGH taken, next 108");
	CHECK(ur_put(&r, 100, (const unsigned char *)"ABCD", 4) == 1, "a piece taken already: none new");
	CHECK(ur_put(&r, 124, (const unsigned char *)"Z", 1) == -1, "past the window (16): not kept");
	CHECK(ur_put(&r, 120, (const unsigned char *)"WXYZ", 4) == 0 && ur_put(&r, 110, (const unsigned char *)"KL", 2) == 0 &&
	      r.np == 2 && ur_put(&r, 112, (const unsigned char *)"MNOPQRST", 8) == 0 && r.np == 1 &&
	      r.p[0].off == 110 && r.p[0].len == 14, "runs joined by a piece between them: one run 110-124");
	CHECK(ur_put(&r, 108, (const unsigned char *)"IJ", 2) == 0 && ur_take(&r, b, 5) == 5 && !memcmp(b, "IJKLM", 5) &&
	      ur_take(&r, b, 16) == 11 && !memcmp(b, "NOPQRSTWXY", 10), "taken in two goes across the window's end");
	CHECK(ur_held(&r) == 0 && ur_gap(&r, &off) == 0, "nothing held, no gap");
	/* the runs full: a piece at the gap still kept (the furthest run let go), one past them all not */
	{
		static unsigned char w2[65536];
		int k, ok = 1;
		ur_init(&r, w2, sizeof(w2), 0);
		for (k = 0; k < UR_PIECES; k++)
			ok &= ur_put(&r, (unsigned long)(100 + k * 20), stream, 10) == 0;
		CHECK(ok && r.np == UR_PIECES && ur_put(&r, 5000, stream, 10) == -1 &&
		      ur_put(&r, 0, stream, 50) == 0 && r.np == UR_PIECES && ur_take(&r, b, 16) == 16 &&
		      r.p[r.np - 1].off == 100 + (UR_PIECES - 2) * 20, "the runs full: the gap's piece kept, the furthest run let go");
	}
	/* the whole run */
	CHECK(run(300000, 0, 0, 0, 4096), "300 KB in order, taken a little at a time");
	CHECK(run(300000, 10, 0, 0, 4096), "a tenth lost, sent again at the gap");
	CHECK(run(300000, 0, 5, 0, 4096), "a fifth swapped with the next");
	CHECK(run(300000, 7, 6, 4, 2000), "lost, swapped and doubled, taken in small goes");
	CHECK(run(390000, 3, 3, 3, 700), "a third lost, swapped and doubled");
	CHECK(run(390000, 2, 0, 0, 300), "half lost, taken in small goes (the runs fill)");
	printf("udpring: %s\n", fails ? "FAILED" : "all passed");
	return fails != 0;
}
