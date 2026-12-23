/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * FSBENCH.TTP: the frame-coding study's unpacking on the Atari (fsdump.py's
 * files, C:\FS\*.FSB): each way's frames, held in memory, unpacked into a
 * buffer in ST RAM laid out as the window's rows, one after the other as
 * fast as it goes, on the 200 Hz clock. 68000 code, built -O2 as EVideo
 * is; TD also through vid_frame (vidcopy.S, what EVideo uses today), for
 * the C against the assembly. Lines to the emulator's console:
 *   FSB NAME: frames N, ms T, average A ms a frame, worst W, bytes B, sum S
 * the last "FSB done". The sum: the buffer's words added after the last
 * frame (every way of one case must give the same).
 */
#include <stdio.h>
#include <string.h>
#include "tos.h"
#include "util.h"
#include "inflate.h"

long nf_on = 1;

const u8 *vid_frame(const u8 *src, u8 *row, long stride, long upr, long shift);

static u16 be16(const u8 *p) { return *(const u16 *)p; }	/* (the 68000's order; every field even) */
static u32 be32(const u8 *p) { return (u32)be16(p) << 16 | be16(p + 2); }

static char line[160];
static int w, h, gb, upr, nfr, way;
static long stride;
static u8 *scr, *book;

static void say(const char *s)
{
	nf_debug(s);
	nf_debug("\n");
}

/* a body of runs (TD, MK, TK, TM) onto the buffer */
static void runs(const u8 *p, int bymask)
{
	short dy = (short)be16(p), dx = (short)be16(p + 2);
	int n = be16(p + 4), planes = gb >> 1;
	long move = (long)dy * stride + (long)dx * gb;
	u16 x = 0;
	u8 *row = scr;
	p += 6;
	while (n--) {
		u16 skip = be16(p), c = be16(p + 2), kind = c >> 13, i;
		u8 *d;
		c &= 0x1fff;
		p += 4;
		x += skip;
		while (x >= upr) {
			x -= upr;
			row += stride;
		}
		d = row + (long)x * gb;
		x += c;
		if (kind == 0 && !bymask) {
			long nl = ((long)c * gb) >> 2;
			u32 *s = (u32 *)p, *t = (u32 *)d;
			while (nl--)
				*t++ = *s++;
			if (gb == 2 && (c & 1))
				*(u16 *)t = *(u16 *)s;
			p += (long)c * gb;
		} else if (kind == 0) {
			const u8 *m = p;
			const u16 *s = (const u16 *)(p + ((c + 1) & ~1));
			for (i = 0; i < c; i++, d += gb) {
				u8 b = *m++;
				u16 *t = (u16 *)d;
				int k;
				for (k = 0; b; k++, b <<= 1)
					if (b & 0x80)
						t[k] = *s++;
				(void)planes;
			}
			p = (const u8 *)s;
		} else if (kind == 1) {
			const u32 *s = (const u32 *)p;
			int nl = gb >> 2;
			for (i = 0; i < c; i++) {
				u32 *t = (u32 *)d;
				int k;
				if (gb == 2)
					*(u16 *)t = *(const u16 *)s;
				else
					for (k = 0; k < nl; k++)
						t[k] = s[k];
				d += gb;
			}
			p += gb;
		} else if (kind == 4) {
			/* (VQ) a u16 a group: the book's, or the group's bytes */
			for (i = 0; i < c; i++, d += gb) {
				u16 e = be16(p);
				const u32 *s;
				u32 *t = (u32 *)d;
				int k, nl = gb >> 2;
				p += 2;
				if (e & 0x8000) {
					u32 *b = (u32 *)(book + (long)(e & 0x7fff) * gb);
					s = (const u32 *)p;
					if (gb == 2)
						*(u16 *)t = *(u16 *)b = *(const u16 *)s;
					else
						for (k = 0; k < nl; k++)
							t[k] = b[k] = s[k];
					p += gb;
				} else {
					s = (const u32 *)(book + (long)e * gb);
					if (gb == 2)
						*(u16 *)t = *(const u16 *)s;
					else
						for (k = 0; k < nl; k++)
							t[k] = s[k];
				}
			}
		} else {
			const u32 *s = (const u32 *)(kind == 2 ? d - 4 * stride : d + move);
			u32 *t = (u32 *)d;
			long nl = ((long)c * gb) >> 2;
			while (nl--)
				*t++ = *s++;
			if (gb == 2 && (c & 1))
				*(u16 *)t = *(const u16 *)s;
		}
	}
}

/* the LZ4 block's decoder (the format's sequences: literals, then a
   match from up to 64 KB back) */
static long unlz4(const u8 *s, long n, u8 *d)
{
	const u8 *e = s + n;
	u8 *d0 = d;
	while (s < e) {
		u8 t = *s++;
		long l = t >> 4, m;
		const u8 *r;
		if (l == 15) {
			u8 b;
			do
				l += b = *s++;
			while (b == 255);
		}
		while (l--)
			*d++ = *s++;
		if (s >= e)
			break;
		r = d - (s[0] | s[1] << 8);
		s += 2;
		m = t & 15;
		if (m == 15) {
			u8 b;
			do
				m += b = *s++;
			while (b == 255);
		}
		m += 4;
		while (m--)
			*d++ = *r++;
	}
	return d - d0;
}

/* the fast ways: the group's bytes a constant (one function a format,
   the copy unrolled, a dbra loop a run), as an assembly loop would be;
   TD's against vid_frame to see how near the C comes, VQ's for its cost */
#define G_COPY(gb, t, s) do { \
	if ((gb) == 2) *(u16 *)(t) = *(const u16 *)(s); \
	else { u32 *t_ = (u32 *)(t); const u32 *s_ = (const u32 *)(s); \
		t_[0] = s_[0]; t_[1] = s_[1]; \
		if ((gb) >= 12) t_[2] = s_[2]; \
		if ((gb) >= 16) t_[3] = s_[3]; \
		if ((gb) >= 32) { t_[4] = s_[4]; t_[5] = s_[5]; t_[6] = s_[6]; t_[7] = s_[7]; } } \
} while (0)

#define FAST(GB) \
static void td_##GB(const u8 *p) \
{ \
	short n = *(const short *)(p + 4) - 1; \
	u16 x = 0; \
	u8 *row = scr; \
	const u16 *q = (const u16 *)(p + 6); \
	for (; n >= 0; n--) { \
		short c; \
		u8 *d; \
		x += *q++; \
		while (x >= upr) { x -= upr; row += stride; } \
		c = (short)(*q++ & 0x1fff); \
		d = row + (long)x * GB; \
		x += c; \
		for (c--; c >= 0; c--) { G_COPY(GB, d, q); d += GB; q += GB / 2; } \
	} \
} \
static void vq_##GB(const u8 *p) \
{ \
	short n = *(const short *)(p + 4) - 1; \
	u16 x = 0; \
	u8 *row = scr; \
	const u16 *q = (const u16 *)(p + 6); \
	for (; n >= 0; n--) { \
		short c; \
		u8 *d; \
		x += *q++; \
		while (x >= upr) { x -= upr; row += stride; } \
		c = (short)(*q++ & 0x1fff); \
		d = row + (long)x * GB; \
		x += c; \
		for (c--; c >= 0; c--) { \
			u16 e = *q++; \
			if (e & 0x8000) { \
				u8 *b = book + (long)(e & 0x7fff) * GB; \
				G_COPY(GB, d, q); G_COPY(GB, b, q); q += GB / 2; \
			} else \
				G_COPY(GB, d, book + (long)e * GB); \
			d += GB; \
		} \
	} \
}
FAST(2)
FAST(8)
FAST(12)
FAST(16)
FAST(32)

static void fast(const u8 *p, int vq)
{
	switch (gb) {
	case 2: vq ? vq_2(p) : td_2(p); break;
	case 8: vq ? vq_8(p) : td_8(p); break;
	case 12: vq ? vq_12(p) : td_12(p); break;
	case 16: vq ? vq_16(p) : td_16(p); break;
	case 32: vq ? vq_32(p) : td_32(p); break;
	}
}

/* TL (studytile.py's 8x8 tiles in a book, the STV format's way): the frame's new tiles into the book
   (u16 number, the tile's bytes: each row's plane bytes, plane 0 first), then each column of tiles
   a u32 mask (a set bit, the top one the first row: unchanged) and a u16 book number for each clear bit.
   A tile's row is the plane bytes of 8 pixels: they go to the screen's plane words' high byte (an even
   column of tiles) or low byte, so a MOVEP does a row's four planes (68000 to 68030: no 68060, no
   ColdFire), or four byte writes (anywhere) */
#define TROW4(v, d, movep) do { \
	if (movep) __asm__ volatile("movepl %0,%1@(0)" : : "d"(v), "a"(d) : "memory"); \
	else { ((u8 *)(d))[0] = (u8)((v) >> 24); ((u8 *)(d))[2] = (u8)((v) >> 16); \
		((u8 *)(d))[4] = (u8)((v) >> 8); ((u8 *)(d))[6] = (u8)(v); } \
} while (0)

static void tiles(const u8 *p, int movep)
{
	int tb = gb == 8 ? 32 : 64, tx = w >> 3, ty = h >> 3, x, y;
	u16 nn = be16(p);
	p += 2;
	while (nn--) {
		u16 j = be16(p), *t = (u16 *)(book + (long)j * tb);
		const u16 *s = (const u16 *)(p + 2);
		int k;
		for (k = 0; k < tb / 2; k++)
			t[k] = s[k];
		p += 2 + tb;
	}
	for (x = 0; x < tx; x++) {
		u32 m = be32(p);
		u8 *col = scr + (long)(x >> 1) * gb + (x & 1);
		p += 4;
		for (y = 0; y < ty; y++, m <<= 1) {
			const u32 *t;
			u8 *d;
			if (m & 0x80000000UL)
				continue;
			t = (const u32 *)(book + (long)be16(p) * tb);
			p += 2;
			d = col + (long)y * 8 * stride;
			if (gb == 8) {
				u32 v;
				v = t[0]; TROW4(v, d, movep); d += stride;
				v = t[1]; TROW4(v, d, movep); d += stride;
				v = t[2]; TROW4(v, d, movep); d += stride;
				v = t[3]; TROW4(v, d, movep); d += stride;
				v = t[4]; TROW4(v, d, movep); d += stride;
				v = t[5]; TROW4(v, d, movep); d += stride;
				v = t[6]; TROW4(v, d, movep); d += stride;
				v = t[7]; TROW4(v, d, movep);
			} else {
				int r;
				for (r = 0; r < 8; r++, d += stride, t += 2) {
					u32 v = t[0], v2 = t[1];
					TROW4(v, d, movep);
					TROW4(v2, d + 8, movep);
				}
			}
		}
	}
}

static u8 *raw;
static SBUF sb;

static void one(const u8 *b, long n, int asm_td)
{
	if (way == 4) {			/* DF */
		sb_reset(&sb);
		inflate_raw(b + 4, n - 4, &sb, 1L << 20);
		runs((const u8 *)sb.s, 0);
	} else if (way == 5) {		/* L4 */
		unlz4(b + 4, n - 4, raw);
		runs(raw, 0);
	} else if (way == 7) {			/* TL: pass 3 with MOVEP, 4 with byte writes */
		tiles(b, asm_td == 3);
	} else if (asm_td == 2) {
		fast(b, way == 6);
	} else if (asm_td && gb != 12) {
		/* vid_frame takes the runs as they come after the motion */
		u8 *row = scr;
		vid_frame(b + 4, row, stride, upr, gb == 2 ? 1 : gb == 8 ? 3 : gb == 16 ? 4 : gb == 32 ? 5 : 0);
	} else
		runs(b, (way == 1 || way == 3) && gb != 32);	/* (tc16 has no planes: its MK and TM as TD and TK) */
}

static void bench(const char *name)
{
	long fh = Fopen(name, 0), len, i, y;
	u8 *file, *p, hd[16];
	u32 t0, tl, worst = 0, sum = 0, bytes = 0;
	int pass, f;
	if (fh < 0)
		return;
	len = Fseek(0L, (int)fh, 2);
	Fseek(0L, (int)fh, 0);
	file = Malloc(len);
	if (!file) {
		Fclose((int)fh);
		sprintf(line, "FSB %s: not enough memory (%ld)", name, len);
		say(line);
		return;
	}
	Fread((int)fh, len, file);
	Fclose((int)fh);
	memcpy(hd, file, 16);
	w = be16(hd + 4), h = be16(hd + 6), gb = be16(hd + 8), upr = be16(hd + 10), nfr = be16(hd + 12), way = be16(hd + 14);
	stride = (long)upr * gb;
	if (!scr) {
		scr = Malloc(stride * h + 64);
		raw = Malloc(stride * h * 2 + 4096);
		book = Malloc(4096L * 32);
	}
	for (pass = 0; pass < 5; pass++) {
		/* (pass 1: vid_frame, TD only; pass 2: the fast C, TD and VQ) */
		if (way == 7 ? pass < 3 : pass > 2)
			continue;
		if ((pass == 1 && (way != 0 || gb == 12)) || (pass == 2 && way != 0 && way != 6))
			continue;
		memset(scr, 0, (size_t)(stride * h));
		t0 = tl = tos_ms();
		p = file + 16;
		for (f = 0; f < nfr; f++) {
			long n = (long)be32(p);
			u32 t;
			one(p + 4, n, pass);
			bytes += (u32)n;
			p += 4 + n;
			t = tos_ms();
			if (t - tl > worst)
				worst = t - tl;
			tl = t;
		}
		for (y = 0; y < h; y++)
			for (i = 0; i < stride / 2; i++)
				sum += ((u16 *)(scr + y * stride))[i];
		sprintf(line, "FSB %s%s: frames %d, ms %lu, average %lu ms a frame, worst %lu, bytes %lu, sum %08lx",
			name, pass == 1 ? " (vid_frame)" : pass == 2 ? " (fast C)" : pass == 3 ? " (movep)" : pass == 4 ? " (bytes)" : "", nfr, (unsigned long)(tl - t0),
			(unsigned long)((tl - t0) / (u32)nfr), (unsigned long)worst, (unsigned long)bytes, (unsigned long)sum);
		say(line);
		worst = bytes = sum = 0;
	}
	Mfree(file);
}

int main(int argc, char **argv)
{
	static const char *ways[] = { "TD", "MK", "TK", "TM", "DF", "L4", "VQ", "TL" };
	char name[32];
	int i;
	tos_ms();
	sb_init(&sb);
	for (i = 0; i < 8; i++) {
		sprintf(name, "C:\\FS\\%s.FSB", ways[i]);
		bench(name);
	}
	say("FSB done");
	return 0;
}
