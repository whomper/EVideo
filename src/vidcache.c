/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vidcache.c - the video kept in memory as it came (vidcache.h). The
 * chunks in a table in the order they came, each with its first position
 * and the bytes in it; the pictures kept in another, oldest first. A
 * packet's place is found from the last one asked for (the player reads
 * them in order), else by halving the table.
 */
#include <string.h>
#include "vidcache.h"

typedef struct {
	unsigned char *mem;
	long size, used;	/* its bytes, and those taken */
	long pos;		/* the position of its first byte */
} CHUNK;

typedef struct {
	unsigned char *pic;
	long n, pos, pn;	/* the picture's bytes; the palette packet's, after them (0: none) */
	unsigned long ms;
} SNAP;

static void *(*v_alloc)(long n);
static void (*v_release)(void *p);
static CHUNK ch[VC_CHUNKS];
static int nch;			/* chunks in the table: ch[0] the oldest */
static SNAP sn[VC_SNAPS];
static int nsn;
static long bytes, budget, end_pos, play_pos;
static unsigned long last_ms = VC_NONE, from;
static long floor_pos;			/* where a stream starts in memory (0, or a join: vc_floor) */
static int ended, tt, hint;

void vc_setup(void *(*alloc)(long n), void (*release)(void *p))
{
	v_alloc = alloc;
	v_release = release;
}

static void drop_snap(int i)
{
	bytes -= sn[i].n + sn[i].pn;
	v_release(sn[i].pic);
	memmove(&sn[i], &sn[i + 1], (size_t)(nsn - i - 1) * sizeof(SNAP));
	nsn--;
}

void vc_free(void)
{
	while (nsn)
		drop_snap(nsn - 1);
	while (nch)
		v_release(ch[--nch].mem);
	bytes = end_pos = play_pos = floor_pos = 0;
	last_ms = VC_NONE;
	ended = hint = 0;
}

void vc_reset(long b, unsigned long from_ms)
{
	vc_free();
	budget = b;
	from = from_ms;
}

long vc_start(void)
{
	return nch ? ch[0].pos : end_pos;
}

long vc_end(void)
{
	return end_pos;
}

/* the oldest chunk, when it is wholly before the place played: gone, and
   the pictures in it. 1 when one went. With keep, a chunk of sz bytes
   gives its memory to *keep (once) instead of back to the system: the
   next chunk in it, with no Malloc that a 1 MB ST may not answer (and
   then the last chunk may go too, all of it played) */
static int drop_oldest(long sz, unsigned char **keep)
{
	long upto;
	int reuse = keep && !*keep && ch[0].size == sz;
	if (nch < (reuse ? 1 : 2) || ch[0].pos + ch[0].used > play_pos)
		return 0;
	upto = nch > 1 ? ch[1].pos : end_pos;
	bytes -= ch[0].size;
	if (reuse)
		*keep = ch[0].mem;
	else
		v_release(ch[0].mem);
	memmove(&ch[0], &ch[1], (size_t)(nch - 1) * sizeof(CHUNK));
	nch--;
	hint = 0;
	while (nsn && sn[0].pos < upto)
		drop_snap(0);
	return 1;
}

int vc_put(const unsigned char *pkt, long n, unsigned long ms)
{
	CHUNK *c = nch ? &ch[nch - 1] : 0;
	if (n <= 0)
		return -1;
	if (!c || c->size - c->used < n) {
		long sz = n > VC_CHUNK ? n : VC_CHUNK;
		unsigned char *m = 0;
		while (bytes + sz > budget || nch >= VC_CHUNKS)
			if (!drop_oldest(sz, &m))
				break;
		if (!m && (bytes + sz > budget || nch >= VC_CHUNKS))
			return -1;
		while (!m && !(m = v_alloc(sz)))
			if (!drop_oldest(sz, &m))
				return nch ? -1 : -2;	/* (-2: none at all, nothing to wait for) */
		c = &ch[nch++];
		c->mem = m;
		c->size = sz;
		c->used = 0;
		c->pos = end_pos;
		bytes += sz;
	}
	memcpy(c->mem + c->used, pkt, (size_t)n);
	c->used += n;
	end_pos += n;
	if (ms != VC_NONE)
		last_ms = ms;
	return 0;
}

static int chunk_of(long pos)
{
	int lo = 0, hi = nch - 1;
	if (hint < nch && pos >= ch[hint].pos && pos < ch[hint].pos + ch[hint].used)
		return hint;
	if (hint + 1 < nch && pos >= ch[hint + 1].pos && pos < ch[hint + 1].pos + ch[hint + 1].used)
		return ++hint;
	while (lo <= hi) {
		int m = (lo + hi) / 2;
		if (pos < ch[m].pos)
			hi = m - 1;
		else if (pos >= ch[m].pos + ch[m].used)
			lo = m + 1;
		else
			return hint = m;
	}
	return -1;
}

long vc_get(long pos, const unsigned char **p)
{
	int i;
	const unsigned char *b;
	long left, n;
	if (pos >= end_pos)
		return 0;
	if (pos < vc_start() || (i = chunk_of(pos)) < 0)
		return -1;
	b = ch[i].mem + (pos - ch[i].pos);
	left = ch[i].pos + ch[i].used - pos;
	if (left < 8)
		return -1;
	n = 8 + ((long)b[4] << 24 | (long)b[5] << 16 | (long)b[6] << 8 | b[7]);
	if (n > left)
		return -1;	/* (not a packet's start) */
	*p = b;
	return n;
}

void vc_playing(long pos)
{
	play_pos = pos;
}

int vc_snap_due(unsigned long ms)
{
	/* (the last picture at or before ms: none, or VC_SNAP_MS before it;
	   played again after a jump back, the ones kept the first time do) */
	int i = nsn - 1;
	while (i >= 0 && sn[i].ms > ms)
		i--;
	return i < 0 || ms - sn[i].ms >= VC_SNAP_MS;
}

int vc_snap(long pos, unsigned long ms, const unsigned char *pic, long n)
{
	return vc_snap_pal(pos, ms, pic, n, 0, 0);
}

int vc_snap_pal(long pos, unsigned long ms, const unsigned char *pic, long n, const unsigned char *pal, long pn)
{
	unsigned char *m;
	int i;
	if (!pal || pn < 0)
		pn = 0;
	if (n <= 0 || pos < vc_start() || pos > end_pos)
		return -1;
	if (nsn >= VC_SNAPS)
		drop_snap(0);
	while (bytes + n + pn > budget)
		if (!drop_oldest(0, 0)) {
			if (nsn > 1 && sn[0].ms < ms)
				drop_snap(0);	/* (the oldest picture rather than none) */
			else
				return -1;
		}
	if (!(m = v_alloc(n + pn)))
		return -1;
	for (i = 0; i < nsn && sn[i].ms < ms; i++)
		;
	if (i < nsn && sn[i].ms == ms) {	/* (the same frame again: kept already) */
		v_release(m);
		return 0;
	}
	memmove(&sn[i + 1], &sn[i], (size_t)(nsn - i) * sizeof(SNAP));
	nsn++;
	memcpy(m, pic, (size_t)n);
	if (pn)
		memcpy(m + n, pal, (size_t)pn);
	sn[i].pic = m;
	sn[i].n = n;
	sn[i].pn = pn;
	sn[i].pos = pos;
	sn[i].ms = ms;
	bytes += n + pn;
	return 0;
}

const unsigned char *vc_pal(const unsigned char *pic, long *pn)
{
	int i;
	*pn = 0;
	for (i = 0; i < nsn; i++)
		if (sn[i].pic == pic && pic) {
			*pn = sn[i].pn;
			return sn[i].pn ? pic + sn[i].n : 0;
		}
	return 0;
}

int vc_snaps(void)
{
	return nsn;
}

int vc_snap_get(int i, long *pos, unsigned long *ms, const unsigned char **pic, long *n)
{
	if (i < 0 || i >= nsn)
		return -1;
	*pos = sn[i].pos;
	*ms = sn[i].ms;
	*pic = sn[i].pic;
	*n = sn[i].n;
	return 0;
}

int vc_find(unsigned long ms, long *pos, unsigned long *at, const unsigned char **pic)
{
	int i;
	if (last_ms == VC_NONE || (ms > last_ms && !ended))
		return -1;
	for (i = nsn - 1; i >= 0; i--)
		if (sn[i].ms <= ms && sn[i].pos >= vc_start() && sn[i].pos >= floor_pos)
			break;
	if (i >= 0) {
		*pos = sn[i].pos;
		*at = sn[i].ms;
		*pic = sn[i].pic;
		return 0;
	}
	if (vc_start() <= floor_pos && ms >= from) {
		*pos = floor_pos;
		*at = from;
		*pic = 0;
		return 0;
	}
	return -1;
}

unsigned long vc_first_ms(void)
{
	int i;
	if (last_ms == VC_NONE)
		return VC_NONE;
	if (vc_start() <= floor_pos)
		return from;
	for (i = 0; i < nsn; i++)
		if (sn[i].pos >= vc_start() && sn[i].pos >= floor_pos)
			return sn[i].ms;
	return VC_NONE;
}

unsigned long vc_last_ms(void)
{
	return last_ms;
}

void vc_floor(long pos, unsigned long ms)
{
	while (nsn && sn[0].pos < pos)
		drop_snap(0);
	floor_pos = pos;
	from = ms;
}

void vc_ended(void)
{
	ended = 1;
}

int vc_whole(void)
{
	return ended && from == 0 && vc_start() == 0 && last_ms != VC_NONE;
}

long vc_bytes(void)
{
	return bytes;
}

long vc_budget(void)
{
	return budget;
}

int vc_tt(void)
{
	return tt;
}

void vc_set_tt(int on)
{
	tt = on;
}
