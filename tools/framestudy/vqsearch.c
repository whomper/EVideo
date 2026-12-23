/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * The codebook's search on the Gateway, timed (the frame-coding study):
 * vqfeat.py's changed groups, frame by frame, each matched in a book of
 * 4096 (the oldest replaced first) or put in it, as studyq.py's vq:
 *   brute     every entry looked at
 *   buckets   the entries kept by their average colour (a cube of 8s a
 *             gun); only the buckets within R of the group's looked at
 * Each: milliseconds a frame on this machine, and how many groups were
 * found in the book (the buckets may miss a few the brute finds).
 *
 *   cc -O2 -o vqsearch vqsearch.c; ./vqsearch FEATURES [THRESHOLD]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#ifndef K
#define K 4096
#endif
#define CUBE 32			/* the buckets a gun: 256 / 8 */

static float book[K][12];
static int used, slot;
/* the buckets: each entry's next and previous in its bucket, its bucket */
static int head[CUBE * CUBE * CUBE], nxt[K], prv[K], where[K];

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static float dist(const float *a, const float *b, float stop)
{
	float s = 0;
	int i;
	for (i = 0; i < 12; i++) {
		s += fabsf(a[i] - b[i]);
		if (s > stop)
			return s;
	}
	return s;
}

static int bucket_of(const float *f, int *c)
{
	int g;
	for (g = 0; g < 3; g++) {
		float m = (f[g] + f[3 + g] + f[6 + g] + f[9 + g]) / 4;
		int v = (int)(m / (256 / CUBE));
		c[g] = v < 0 ? 0 : v >= CUBE ? CUBE - 1 : v;
	}
	return (c[0] * CUBE + c[1]) * CUBE + c[2];
}

static void unlink_e(int e)
{
	if (where[e] < 0)
		return;
	if (prv[e] >= 0)
		nxt[prv[e]] = nxt[e];
	else
		head[where[e]] = nxt[e];
	if (nxt[e] >= 0)
		prv[nxt[e]] = prv[e];
	where[e] = -1;
}

static void link_e(int e, int b)
{
	prv[e] = -1;
	nxt[e] = head[b];
	if (head[b] >= 0)
		prv[head[b]] = e;
	head[b] = e;
	where[e] = b;
}

/* the near entry, or -1 */
static int find(const float *f, float lim, int r)
{
	int e, best = -1;
	float bd = lim;
	if (r < 0) {
		for (e = 0; e < used; e++) {
			float d = dist(f, book[e], bd);
			if (d <= bd)
				bd = d, best = e;
		}
		return best;
	}
	{
		int c[3], x, y, z;
		bucket_of(f, c);
		for (x = c[0] - r; x <= c[0] + r; x++)
			for (y = c[1] - r; y <= c[1] + r; y++)
				for (z = c[2] - r; z <= c[2] + r; z++) {
					if (x < 0 || y < 0 || z < 0 || x >= CUBE || y >= CUBE || z >= CUBE)
						continue;
					for (e = head[(x * CUBE + y) * CUBE + z]; e >= 0; e = nxt[e]) {
						float d = dist(f, book[e], bd);
						if (d <= bd)
							bd = d, best = e;
					}
				}
	}
	return best;
}

static void run(const unsigned char *data, int frames, float t, int r)
{
	const unsigned char *p = data;
	long groups = 0, hits = 0;
	double t0, worst = 0, all = 0;
	int fr, i, c[3];
	used = slot = 0;
	memset(head, 0xff, sizeof(head));
	memset(where, 0xff, sizeof(where));
	for (fr = 0; fr < frames; fr++) {
		unsigned n;
		memcpy(&n, p, 4);
		p += 4;
		t0 = now();
		for (i = 0; i < (int)n; i++) {
			const float *f = (const float *)(p + (long)i * 48);
			if (find(f, t * 12, r) >= 0) {
				hits++;
				continue;
			}
			/* into the book */
			unlink_e(slot);
			memcpy(book[slot], f, 48);
			if (r >= 0)
				link_e(slot, bucket_of(f, c));
			slot = (slot + 1) % K;
			if (used < K)
				used++;
		}
		t0 = now() - t0;
		all += t0;
		if (t0 > worst)
			worst = t0;
		groups += n;
		p += (long)n * 48;
	}
	printf("  %-12s %7.2f ms a frame (worst %6.2f), %5.1f groups a frame, %4.1f%% found in the book\n",
	       r < 0 ? "brute" : r == 1 ? "buckets R1" : r == 2 ? "buckets R2" : "buckets R3",
	       all / frames, worst, (double)groups / frames, 100.0 * hits / (groups ? groups : 1));
}

int main(int argc, char **argv)
{
	FILE *f;
	long len;
	unsigned char *data;
	int frames;
	float t = argc > 2 ? (float)atof(argv[2]) : 8;
	if (argc < 2 || !(f = fopen(argv[1], "rb")))
		return fprintf(stderr, "vqsearch FEATURES [THRESHOLD]\n"), 2;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	data = malloc((size_t)len);
	if (!data || fread(data, 1, (size_t)len, f) != (size_t)len)
		return 2;
	fclose(f);
	memcpy(&frames, data, 4);
	printf("%s: %d frames, threshold %g\n", argv[1], frames, t);
	run(data + 4, frames, t, -1);
	run(data + 4, frames, t, 1);
	run(data + 4, frames, t, 2);
	return 0;
}
