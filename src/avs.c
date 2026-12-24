/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * avs.c - the Gateway's video stream: packets, the head, the palette, a
 * frame checked and applied (avs.h). Every count and length that comes
 * from the network is checked before anything is read past it. Byte reads
 * only (a 68000 faults on a word at an odd address; -fdisable-tree-bswap
 * keeps GCC from joining them).
 */
#include <string.h>
#include "avs.h"

static unsigned be16(const unsigned char *p)
{
	return (unsigned)p[0] << 8 | p[1];
}

static unsigned long be32(const unsigned char *p)
{
	return (unsigned long)be16(p) << 16 | be16(p + 2);
}

int avs_group_bytes(int format)
{
	switch (format) {
	case AVS_MONO: return 2;
	case AVS_ST2: return 4;
	case AVS_ST4: return 8;
	case AVS_F6: return 12;
	case AVS_F8: return 16;
	case AVS_TC16: return 32;
	case AVS_C8: return 16;
	}
	return 0;
}

long avs_next(const unsigned char *buf, unsigned long n, unsigned long max, AVS_PKT *p)
{
	unsigned long len;
	if (n < 8)
		return 0;
	len = be32(buf + 4);
	if ((len & 1) || len > max)
		return -1;
	if (n < 8 + len)
		return 0;
	p->type = buf[0];
	p->flags = buf[1];
	p->body = buf + 8;
	p->len = len;
	return (long)(8 + len);
}

int avs_head(const AVS_PKT *p, AVS_HEAD *h, const char **why)
{
	const unsigned char *b = p->body;
	unsigned tl, i;
	*why = "the stream's head is damaged";
	if (p->type != 'H' || p->len < AVS_HEAD_MIN)
		return -1;
	memset(h, 0, sizeof(*h));
	h->version = (int)be16(b);
	h->format = (int)be16(b + 2);
	h->w = (int)be16(b + 4);
	h->h = (int)be16(b + 6);
	h->fps100 = (int)be16(b + 8);
	h->sound = (int)be16(b + 10);
	h->rate = be32(b + 12);
	h->duration_ms = be32(b + 16);
	tl = be16(b + 20);
	if (h->version != 1) {
		*why = "the Gateway's video service is another version";
		return -1;
	}
	h->gbytes = avs_group_bytes(h->format);
	if (!h->gbytes) {
		*why = "the Gateway sent a picture format EVideo doesn't know";
		return -1;
	}
	if (h->w < 16 || h->w > 640 || (h->w & 15) || h->h < 1 || h->h > 480 || h->fps100 < 100 || h->fps100 > 5000)
		return -1;
	/* the sound: none (its rate 0), or a form the DMA plays at a rate it could */
	if (h->sound ? (avs_sound_bytes(h->sound) == 0 || h->rate < 6000 || h->rate > 50066) : h->rate != 0) {
		*why = "the Gateway sent a sound EVideo doesn't know";
		return -1;
	}
	if (AVS_HEAD_MIN + tl > p->len)
		return -1;
	if (tl > AVS_TITLE_MAX)
		tl = AVS_TITLE_MAX;
	for (i = 0; i < tl; i++) {
		unsigned char c = b[AVS_HEAD_MIN + i];
		h->title[i] = (char)(c < 32 ? '?' : c);
	}
	h->title[tl] = 0;
	h->upr = h->w / 16;
	*why = "";
	return 0;
}

int avs_sound_bytes(int sound)
{
	switch (sound) {
	case AVS_S8M: case AVS_U8M: case AVS_M8M: return 1;
	case AVS_S8S: case AVS_M8S: return 2;
	case AVS_P12M: case AVS_P12S: return 3;
	case AVS_S16S: return 4;
	}
	return 0;
}

int avs_sound_frames(int sound)
{
	return sound == AVS_P12M ? 2 : 1;
}

int avs_sound(const AVS_PKT *p, const AVS_HEAD *h, unsigned long *ms, const unsigned char **d, long *n)
{
	unsigned long len;
	int bpf = avs_sound_bytes(h->sound);
	if (p->type != 'A' || !bpf || p->len < 4)
		return -1;
	len = p->len - 4;
	if (len % (unsigned long)bpf)
		return -1;
	*ms = be32(p->body);
	*d = p->body + 4;
	*n = (long)len;
	return 0;
}

int avs_palette(const AVS_PKT *p, int *first, int *count, const unsigned char **rgb)
{
	unsigned f, c;
	if (p->type != 'P' || p->len < 4)
		return -1;
	f = be16(p->body);
	c = be16(p->body + 2);
	if (c < 1 || f + c > 256 || 4 + 3 * (unsigned long)c > p->len)
		return -1;
	*first = (int)f;
	*count = (int)c;
	*rgb = p->body + 4;
	return 0;
}

static int check_tiles(const AVS_PKT *p, const AVS_HEAD *h, unsigned long *ms)
{
	const unsigned char *b = p->body;
	unsigned long tb = 4UL * (unsigned long)h->gbytes, at = 6, n, gx, gy, x, y;
	if (p->len < 6 || (h->w & 7) || (h->h & 7) || h->gbytes < 8 || h->format == AVS_TC16 || h->format == AVS_MONO)
		return -1;
	*ms = be32(b);
	n = be16(b + 4);
	gx = (unsigned long)h->w / 8, gy = (unsigned long)h->h / 8;
	while (n--) {
		if (at + 2 + tb > p->len || be16(b + at) >= AVS_TILES)
			return -1;
		at += 2 + tb;
	}
	for (x = 0; x < gx; x++)
		for (y = 0; y < gy; y += 32) {
			unsigned long m, r, rows = gy - y < 32 ? gy - y : 32;
			if (at + 4 > p->len)
				return -1;
			m = be32(b + at);
			at += 4;
			for (r = 0; r < 32; r++) {
				if (r >= rows) {
					if (!(m >> (31 - r) & 1))
						return -1;
				} else if (!(m >> (31 - r) & 1)) {
					if (at + 2 > p->len || be16(b + at) >= AVS_TILES)
						return -1;
					at += 2;
				}
			}
		}
	return at == p->len || at + 1 == p->len ? 0 : -1;
}

int avs_check_frame(const AVS_PKT *p, const AVS_HEAD *h, unsigned long *ms)
{
	const unsigned char *b = p->body;
	unsigned long at = 6, pos = 0, total = (unsigned long)h->upr * (unsigned long)h->h, col = 0;
	unsigned long upr = h->upr;
	unsigned runs, i;
	if (p->type == 'T')
		return check_tiles(p, h, ms);
	if ((p->type != 'V' && p->type != 'Q') || p->len < 6)
		return -1;
	*ms = be32(b);
	runs = be16(b + 4);
	for (i = 0; i < runs; i++) {
		unsigned long skip, cnt;
		if (at + 4 > p->len)
			return -1;
		skip = be16(b + at);
		cnt = be16(b + at + 2);
		pos += skip;
		/* (inside the picture, and inside its row: vid_frame copies a run
		   along one line of the screen. The column kept as it goes, rows
		   taken off one at a time: a division a run is the 68000's
		   slowest, 25 ms a turn on an ST) */
		col += skip;
		while (col >= upr && pos < total)
			col -= upr;
		if (cnt == 0 || pos >= total || cnt > upr - col)
			return -1;
		if (p->type == 'Q') {
			/* (a u16 a group: the book's number, or 0x8000 | its place
			   and its bytes; each inside the book) */
			unsigned long k;
			at += 4;
			for (k = 0; k < cnt; k++) {
				unsigned e;
				if (at + 2 > p->len)
					return -1;
				e = be16(b + at);
				at += 2;
				if ((e & 0x7fff) >= AVS_BOOK)
					return -1;
				if (e & 0x8000)
					at += (unsigned long)h->gbytes;
			}
		} else
			at += 4 + cnt * (unsigned long)h->gbytes;
		if (at > p->len)
			return -1;
		pos += cnt;
		col += cnt;
	}
	/* the packet may be one byte longer than its runs (made even); no more */
	return at == p->len || at + 1 == p->len ? 0 : -1;
}

void avs_apply(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride)
{
	const unsigned char *s = p->body + 6;
	unsigned runs = be16(p->body + 4), i;
	unsigned long pos = 0;
	int gb = h->gbytes;
	for (i = 0; i < runs; i++) {
		unsigned long cnt;
		pos += be16(s);
		cnt = be16(s + 2);
		s += 4;
		while (cnt) {
			/* (a run goes on to the next row where it reaches a row's end) */
			unsigned long y = pos / (unsigned long)h->upr, x = pos % (unsigned long)h->upr;
			unsigned long n = (unsigned long)h->upr - x;
			if (n > cnt)
				n = cnt;
			memcpy(pic + (long)y * stride + (long)x * gb, s, (size_t)(n * gb));
			s += n * gb;
			pos += n;
			cnt -= n;
		}
	}
}

void avs_apply_q(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride, unsigned char *book)
{
	const unsigned char *s = p->body + 6;
	unsigned runs = be16(p->body + 4), i;
	unsigned long pos = 0;
	int gin = h->gbytes, gout = h->format == AVS_F6 ? 16 : gin;
	for (i = 0; i < runs; i++) {
		unsigned long cnt;
		pos += be16(s);
		cnt = be16(s + 2);
		s += 4;
		while (cnt--) {
			unsigned long y = pos / (unsigned long)h->upr, x = pos % (unsigned long)h->upr;
			unsigned e = be16(s);
			unsigned char *d = pic + (long)y * stride + (long)x * gout, *b = book + (long)(e & 0x7fff) * gout;
			s += 2;
			if (e & 0x8000) {
				memcpy(b, s, (size_t)gin);
				if (gout > gin)
					memset(b + gin, 0xff, (size_t)(gout - gin));	/* (f6: planes 6 and 7) */
				s += gin;
			}
			memcpy(d, b, (size_t)gout);
			pos++;
		}
	}
}

void avs_apply_t(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride, unsigned char *tbook)
{
	const unsigned char *s = p->body + 6;
	unsigned long n = be16(p->body + 4), gx = (unsigned long)h->w / 8, gy = (unsigned long)h->h / 8, x, y, r;
	int planes = h->gbytes / 2, tb = 8 * planes, gout = h->format == AVS_F6 ? 16 : h->gbytes, k;
	while (n--) {
		memcpy(tbook + (long)be16(s) * tb, s + 2, (size_t)tb);
		s += 2 + tb;
	}
	for (x = 0; x < gx; x++)
		for (y = 0; y < gy; y += 32) {
			unsigned long m = be32(s);
			s += 4;
			for (r = 0; r < 32 && y + r < gy; r++) {
				const unsigned char *t;
				unsigned char *d;
				if (m >> (31 - r) & 1)
					continue;
				t = tbook + (long)be16(s) * tb;
				s += 2;
				d = pic + (long)((y + r) * 8) * stride + (long)(x >> 1) * gout + (long)(x & 1);
				for (k = 0; k < 8; k++, d += stride) {
					int q;
					for (q = 0; q < planes; q++)
						d[2 * q] = t[k * planes + q];
					for (; q < gout / 2; q++)
						d[2 * q] = 0xff;	/* (f6: planes 6 and 7) */
				}
			}
		}
}

void avs_apply6(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride)
{
	const unsigned char *s = p->body + 6;
	unsigned runs = be16(p->body + 4), i;
	unsigned long pos = 0;
	for (i = 0; i < runs; i++) {
		unsigned long cnt;
		unsigned char *d;
		pos += be16(s);
		cnt = be16(s + 2);
		s += 4;
		d = pic + (long)(pos / (unsigned long)h->upr) * stride + (long)(pos % (unsigned long)h->upr) * 16;
		pos += cnt;
		while (cnt--) {
			memcpy(d, s, 12);
			d[12] = d[13] = d[14] = d[15] = 0xff;
			d += 16;
			s += 12;
		}
	}
}

int avs_end(const AVS_PKT *p, char *text, int n)
{
	unsigned long i, k = 0;
	int st;
	if (p->type != 'E' || p->len < 2)
		return 1;
	st = (int)be16(p->body);
	for (i = 2; i < p->len && k + 1 < (unsigned long)n; i++) {
		unsigned char c = p->body[i];
		if (!c)
			break;
		text[k++] = (char)(c < 32 ? '?' : c);
	}
	if (n > 0)
		text[k] = 0;
	return st ? 1 : 0;
}
