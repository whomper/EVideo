/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * test_resamp.c - src/resamp.c: a sine at 44.1 and 48 kHz, mono and
 * stereo, made the Falcon's 49170 and 24585 Hz, in pieces of every size,
 * against the sine itself at the new rate (within a few steps of 16 bits:
 * linear's error at 1 kHz); the count of frames made right over a whole
 * second; and the same output whatever the pieces were.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "resamp.h"

static int fails, checks;

static void check(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

#define SECS 1

static void one(long in_rate, long out_rate, int ch, int piece)
{
	long n = in_rate * SECS, i, made = 0, most = 0, room;
	short *in = malloc((size_t)(n * ch) * sizeof(short));
	short *out;
	RESAMP r;
	double worst = 0, f = 1000.0;
	char what[120];
	for (i = 0; i < n; i++) {
		double t = (double)i / in_rate;
		in[i * ch] = (short)lrint(20000 * sin(2 * M_PI * f * t));
		if (ch == 2)
			in[i * ch + 1] = (short)lrint(-12000 * sin(2 * M_PI * f * t));
	}
	rs_init(&r, in_rate, out_rate, ch);
	room = rs_most(&r, n) + n;
	out = malloc((size_t)(room * 2) * sizeof(short));
	for (i = 0; i < n;) {
		long k = piece ? (piece + i % 7 < n - i ? piece + i % 7 : n - i) : n;
		long m = rs_run(&r, in + i * ch, k, out + made * 2);
		check(m <= rs_most(&r, k), "within rs_most");
		if (m > most)
			most = m;
		made += m;
		i += k;
	}
	/* the frames made: the second's at the new rate, less those after the last
	   frame's place (they need the next piece's first) */
	snprintf(what, sizeof what, "%ld -> %ld Hz, %d ch, pieces of %d: %ld frames made", in_rate, out_rate, ch, piece, made);
	check(made <= out_rate * SECS + 1 && made >= out_rate * SECS - out_rate / in_rate - 1, what);
	for (i = 0; i < made - 1; i++) {
		double t = (double)i * in_rate / out_rate / in_rate;	/* (output i sits on input i * in / out) */
		double l = 20000 * sin(2 * M_PI * f * t), rr = -12000 * sin(2 * M_PI * f * t);
		double dl = fabs(out[i * 2] - l), dr = fabs(out[i * 2 + 1] - (ch == 2 ? rr : l));
		if (dl > worst)
			worst = dl;
		if (dr > worst)
			worst = dr;
	}
	/* (linear at 1 kHz: under A (pi f / rate)^2 / 2, 203 from 22.05 kHz, 51 from 44.1) */
	snprintf(what, sizeof what, "%ld -> %ld Hz, %d ch, pieces of %d: near the sine (the most %.1f)", in_rate,
		 out_rate, ch, piece, worst);
	check(worst <= 20000 * pow(M_PI * f / in_rate, 2) / 2 + 3, what);
	free(in);
	free(out);
}

/* the same frames whatever the pieces */
static void pieces_same(void)
{
	long n = 44100, i, a = 0, b = 0;
	short *in = malloc((size_t)n * 2 * sizeof(short)), *o1, *o2;
	RESAMP r;
	srand(3);
	for (i = 0; i < n * 2; i++)
		in[i] = (short)(rand() % 65536 - 32768);
	rs_init(&r, 44100, 49170, 2);
	o1 = malloc((size_t)rs_most(&r, n) * 2 * sizeof(short) * 2);
	o2 = malloc((size_t)rs_most(&r, n) * 2 * sizeof(short) * 2);
	a = rs_run(&r, in, n, o1);
	rs_init(&r, 44100, 49170, 2);
	for (i = 0; i < n;) {
		long k = 1 + rand() % 1500;
		if (k > n - i)
			k = n - i;
		b += rs_run(&r, in + i * 2, k, o2 + b * 2);
		i += k;
	}
	check(a == b && !memcmp(o1, o2, (size_t)a * 2 * sizeof(short)), "the same output in one piece or many");
	free(in);
	free(o1);
	free(o2);
}

int main(void)
{
	static const long ins[] = { 44100, 48000, 22050 }, outs[] = { 49170, 24585, 32780 };
	static const int pieces[] = { 0, 1, 1024, 333 };
	int a, b, c, p;
	for (a = 0; a < 3; a++)
		for (b = 0; b < 3; b++)
			for (c = 1; c <= 2; c++)
				for (p = 0; p < 4; p++)
					one(ins[a], outs[b], c, pieces[p]);
	pieces_same();
	printf("resamp: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
