/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * udpring.c - a UDP stream put back in order (udpring.h).
 */
#include <string.h>
#include "udpring.h"

void ur_init(UDPR *r, unsigned char *mem, long size, unsigned long next)
{
	r->hold = mem;
	r->size = size;
	r->next = next;
	r->np = 0;
}

/* (bytes into the window at off, wrapping at its end) */
static void put_bytes(UDPR *r, unsigned long off, const unsigned char *d, long n)
{
	while (n > 0) {
		long at = (long)(off % (unsigned long)r->size), k = r->size - at;
		if (k > n)
			k = n;
		memcpy(r->hold + at, d, (size_t)k);
		off += (unsigned long)k, d += k, n -= k;
	}
}

int ur_put(UDPR *r, unsigned long off, const unsigned char *d, long n)
{
	unsigned long end, lim = r->next + (unsigned long)r->size;
	int i, j;
	if (n <= 0)
		return 1;
	end = off + (unsigned long)n;
	if (end <= r->next)
		return 1;		/* (all taken already) */
	if (off < r->next) {		/* (its head taken already) */
		d += r->next - off;
		off = r->next;
	}
	if (off >= lim)
		return -1;
	if (end > lim)
		end = lim;
	/* the runs it touches or overlaps: i the first ending at or after off,
	   j past the last starting at or before end */
	for (i = 0; i < r->np && r->p[i].off + (unsigned long)r->p[i].len < off; i++)
		;
	for (j = i; j < r->np && r->p[j].off <= end; j++)
		;
	if (j - i == 1 && r->p[i].off <= off && r->p[i].off + (unsigned long)r->p[i].len >= end)
		return 1;		/* (held already) */
	if (j == i && r->np == UR_PIECES) {
		/* (a new run, and none free: the furthest run let go, asked again
		   when its turn comes, unless this one is further still. A piece
		   nearer the gap must always find room, or a gap's bytes asked
		   again could never fill it: EVideo's stream stood still in
		   Hatari, 12 Dec 2026) */
		if (i == r->np)
			return -1;
		r->np--;
		if (j > r->np)
			j = r->np;
	}
	put_bytes(r, off, d, (long)(end - off));
	if (j == i) {			/* a run of its own, between i-1 and i */
		memmove(&r->p[i + 1], &r->p[i], (size_t)(r->np - i) * sizeof(r->p[0]));
		r->p[i].off = off;
		r->p[i].len = (long)(end - off);
		r->np++;
	} else {			/* the runs i to j-1 and it, one run */
		unsigned long a = r->p[i].off < off ? r->p[i].off : off;
		unsigned long b = r->p[j - 1].off + (unsigned long)r->p[j - 1].len;
		if (b < end)
			b = end;
		r->p[i].off = a;
		r->p[i].len = (long)(b - a);
		memmove(&r->p[i + 1], &r->p[j], (size_t)(r->np - j) * sizeof(r->p[0]));
		r->np -= j - i - 1;
	}
	return 0;
}

long ur_take(UDPR *r, unsigned char *out, long max)
{
	long k, got = 0;
	if (!r->np || r->p[0].off != r->next || max <= 0)
		return 0;
	k = r->p[0].len < max ? r->p[0].len : max;
	while (got < k) {
		long at = (long)(r->next % (unsigned long)r->size), m = r->size - at;
		if (m > k - got)
			m = k - got;
		memcpy(out + got, r->hold + at, (size_t)m);
		got += m;
		r->next += (unsigned long)m;
	}
	r->p[0].off += (unsigned long)k;
	r->p[0].len -= k;
	if (!r->p[0].len) {
		memmove(&r->p[0], &r->p[1], (size_t)(r->np - 1) * sizeof(r->p[0]));
		r->np--;
	}
	return got;
}

long ur_gap(const UDPR *r, unsigned long *off)
{
	*off = r->next;
	if (!r->np || r->p[0].off == r->next)
		return 0;
	return (long)(r->p[0].off - r->next);
}

long ur_held(const UDPR *r)
{
	long n = 0;
	int i;
	for (i = 0; i < r->np; i++)
		n += r->p[i].len;
	return n;
}
