/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * direct.c - direct.h: VDEC.OVL loaded (common's ovl_load_tail_pf with
 * ovl_imports: the overlay's calls to malloc and the rest placed at this
 * program's), and the bytes it reads: a file's through GEMDOS, an HTTP or
 * HTTPS (TLS.OVL's) address's in parts (common's http.c with a Range: each part asked once,
 * a few kept, as the MP4's index and its pictures and sound are read in
 * places, not in one run, the pictures' and the sound's each at its own).
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ui.h"
#include "plat.h"
#include "util.h"
#include "http.h"
#include "conn.h"
#include "tls.h"
#include "tlsovl.h"
#include "ovl.h"
#include "vdecovl.h"
#include "evlog.h"
#include "direct.h"

extern const void *const vdec_imports[];
extern const unsigned long vdec_imports_n, vdec_imports_crc;
extern int conn_stop;

static void *image;			/* the overlay, loaded */
static const VDEC_OVL *ov;
static VDEC *dec;			/* the pictures' decoder */
static VDEC *sdec;			/* and the sound's: the same file opened twice, each
					   read at its own place, so the sound is decoded ahead
					   of the pictures as far as its ring takes it (in the
					   file a picture may come a second before its sound) */

static int fh = -1;			/* a file's handle */
static long fpos;			/* its place (no Fseek before a read that follows the last) */
static char url[512];			/* or an address's */
static long size;			/* the source's bytes, -1 not known */

/* ---- the machine ---- */

static void ovl_path(char *p, int n)
{
	snprintf(p, (size_t)n, "%svdec.ovl", app_dir());
}

int dv_capable(const char **why)
{
	static int known = -1;
	static const char *said;
	char p[200];
	if (known < 0) {
		long cpu = get_cookie(0x5F435055L), fpu = get_cookie(0x5F465055L);	/* '_CPU', '_FPU' */
		int cf = get_cookie(0x5F43465FL) != 0;	/* '_CF_' */
		known = 0;
		ovl_path(p, sizeof(p));
		if (!cf && cpu < 40)
			said = "a 68040, 68060 or 68080 decodes; this Atari is slower";
		else if (!cf && !(fpu >> 16))
			said = "this Atari's processor has no FPU, which VDEC.OVL needs";
		else if (pf_size(p) <= 0)
			said = "vdec.ovl isn't beside evideo.prg";
		else
			known = 1;
	}
	if (why)
		*why = known ? "" : said;
	return known;
}

static int ends(const char *s, long n, const char *ext)
{
	long k = (long)strlen(ext), i;
	if (n < k)
		return 0;
	for (i = 0; i < k; i++) {
		char c = s[n - k + i];
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		if (c != ext[i])
			return 0;
	}
	return 1;
}

static int mp4_name(const char *s, long n)
{
	return ends(s, n, ".mp4") || ends(s, n, ".m4v") || ends(s, n, ".mov");
}

int dv_file(const char *path)
{
	return mp4_name(path, (long)strlen(path));
}

int dv_url(const char *u)
{
	const char *q;
	long n;
	if (strncmp(u, "http://", 7) && strncmp(u, "https://", 8))
		return 0;
	q = strpbrk(u, "?#");
	n = q ? (long)(q - u) : (long)strlen(u);
	return mp4_name(u, n);
}

/* ---- the source ---- */

/* https: the family's TLS.OVL beside the program, with CACERT.PEM and the
   files it keeps (ROOTS.DAT, SEED.DAT, SIGS.DAT), as EPlay's; the
   handshake's sums on the DSP where there is one (a CT63's Falcon) */
static void tls_paths(void)
{
	static int done;
	const char *d = app_dir();
	if (done)
		return;
	done = 1;
	snprintf(tls_ovl_path, sizeof(tls_ovl_path), "%stls.ovl", d);
	snprintf(conn_cacert, sizeof(conn_cacert), "%scacert.pem", d);
	snprintf(tls_roots_cache, sizeof(tls_roots_cache), "%sroots.dat", d);
	snprintf(tls_seed_path, sizeof(tls_seed_path), "%sseed.dat", d);
	snprintf(tls_sigs_path, sizeof(tls_sigs_path), "%ssigs.dat", d);
	tls_ovl_dsp(0, 1);
	tls_ovl_dsp(1, 1);
}

/* an address's parts: PARTS of PART bytes each, the oldest used given up */
#define PART (64L << 10)
#define PARTS 8
static struct {
	long at;			/* the part's first byte, -1 none */
	long n;				/* its bytes (fewer only at the end) */
	unsigned long used;
	char *b;
} part[PARTS];
static unsigned long use_n;

static int fetch(long at, char *b, long *got, char *err, int errlen)
{
	HTTPREQ q;
	HTTPRESP rs;
	SBUF body;
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	q.range_from = at;
	q.range_to = at + PART - 1;
	q.timeout_ms = 20000;
	sb_init(&body);
	conn_stop = 0;
	if (!http_request(&q, &body, PART + 1024, &rs, err, errlen)) {
		sb_free(&body);
		return 0;
	}
	if (rs.status == 416) {		/* (past the end) */
		sb_free(&body);
		*got = 0;
		return 1;
	}
	if (rs.status / 100 != 2 || (!rs.ranged && at)) {
		snprintf(err, (size_t)errlen, rs.status / 100 != 2 ? "the server answered %d" :
			 "the server sends the whole file only, not its parts", rs.status);
		sb_free(&body);
		return 0;
	}
	if (rs.range_total >= 0)
		size = rs.range_total;
	*got = body.len < PART ? body.len : PART;
	memcpy(b, body.s, (size_t)*got);
	sb_free(&body);
	return 1;
}

static char rd_err[100];

static long rd(void *u, long pos, unsigned char *buf, long n)
{
	long done = 0;
	(void)u;
	if (fh >= 0) {
		long k;
		if (pos != fpos && Fseek(pos, (short)fh, 0) != pos)
			return -1;
		k = Fread((short)fh, n, buf);
		if (k < 0)
			return -1;
		fpos = pos + k;
		return k;
	}
	while (done < n) {
		long at = (pos + done) / PART * PART, off = pos + done - at, k;
		int i, best = -1;
		if (size >= 0 && pos + done >= size)
			break;
		for (i = 0; i < PARTS; i++)
			if (part[i].at == at)
				break;
		if (i == PARTS) {
			/* (an empty one, else the one used longest ago) */
			for (i = 0; i < PARTS; i++) {
				if (part[i].at < 0) {
					best = i;
					break;
				}
				if (best < 0 || part[i].used < part[best].used)
					best = i;
			}
			i = best;
			part[i].at = -1;
			if (!fetch(at, part[i].b, &part[i].n, rd_err, sizeof(rd_err))) {
				evlog("Direct: a part of the video at %ld didn't come: %s", at, rd_err);
				return -1;
			}
			part[i].at = at;
		}
		part[i].used = ++use_n;
		if (off >= part[i].n)
			break;		/* (the end) */
		k = part[i].n - off < n - done ? part[i].n - off : n - done;
		memcpy(buf + done, part[i].b + off, (size_t)k);
		done += k;
		if (part[i].n < PART)
			break;
	}
	return done;
}

static void source_close(void)
{
	int i;
	if (fh >= 0)
		Fclose((short)fh);
	fh = -1;
	for (i = 0; i < PARTS; i++) {
		free(part[i].b);
		part[i].b = 0;
		part[i].at = -1;
	}
	url[0] = 0;
}

/* ---- the overlay ---- */

static int load(char *err, int errlen)
{
	OVL_IMPORTS im;
	long taken;
	int later = 0;
	char p[200];
	if (image)
		return 1;
	ovl_path(p, sizeof(p));
	ovl_imports_start(&im, "VDCI", vdec_imports, vdec_imports_n, vdec_imports_crc);
	image = ovl_load_tail_pf(p, &taken, err, errlen, ovl_imports, &im, &later);
	if (!image) {
		if (im.result == OVL_IMP_OTHER)
			snprintf(err, (size_t)errlen, "vdec.ovl is from another version of EVideo");
		else if (later)
			snprintf(err, (size_t)errlen, "there isn't enough memory for vdec.ovl");
		return 0;
	}
	ov = (const VDEC_OVL *)image;
	if (ov->magic != VDEC_OVL_MAGIC || ov->abi != VDEC_OVL_ABI) {
		ovl_free(image);
		image = 0;
		ov = 0;
		snprintf(err, (size_t)errlen, "vdec.ovl is from another version of EVideo");
		return 0;
	}
	ovl_flush();
	evlog("Direct: vdec.ovl %s loaded, %ld KB at %08lx", ov->version, taken / 1024, (unsigned long)image);
	return 1;
}

static void unload(void)
{
	if (image)
		ovl_free(image);
	image = 0;
	ov = 0;
}

/* ---- direct.h ---- */

int dv_open(const char *src, int want, VDEC_INFO *info, char *err, int errlen)
{
	dv_close();
	if (!dv_capable(0)) {
		snprintf(err, (size_t)errlen, "this Atari doesn't decode videos");
		return 0;
	}
	if (!strncmp(src, "http://", 7) || !strncmp(src, "https://", 8)) {
		int i;
		tls_paths();
		if (!net_init()) {
			snprintf(err, (size_t)errlen, "there is no network: start STinG or MiNTnet first");
			return 0;
		}
		snprintf(url, sizeof(url), "%s", src);
		size = -1;
		for (i = 0; i < PARTS; i++) {
			part[i].at = -1;
			part[i].b = malloc((size_t)PART);
			if (!part[i].b) {
				source_close();
				snprintf(err, (size_t)errlen, "there isn't enough memory");
				return 0;
			}
		}
	} else {
		long h = Fopen(src, 0);
		if (h < 0) {
			snprintf(err, (size_t)errlen, "the file can't be opened");
			return 0;
		}
		fh = (int)h;
		size = Fseek(0L, (short)h, 2);
		Fseek(0L, (short)h, 0);
		fpos = 0;
	}
	if (!load(err, errlen)) {
		source_close();
		return 0;
	}
	rd_err[0] = 0;
	dec = ov->open(rd, 0, size, want & ~VDEC_SOUND, info, err, errlen);
	if (dec && !info->pictures) {
		snprintf(err, (size_t)errlen, "it has no pictures");
		ov->close(dec);
		dec = 0;
	}
	if (dec && (want & VDEC_SOUND)) {
		VDEC_INFO si;
		char e2[80];
		sdec = ov->open(rd, 0, size, VDEC_SOUND, &si, e2, sizeof(e2));
		if (sdec && si.sound) {
			info->sound = 1;
			info->rate = si.rate;
			info->channels = si.channels;
		} else if (sdec) {
			ov->close(sdec);	/* (none in the file) */
			sdec = 0;
		}
	}
	if (!dec) {
		if (rd_err[0])
			snprintf(err, (size_t)errlen, "%s", rd_err);
		source_close();
		unload();
		return 0;
	}
	return 1;
}

int dv_next_sound(VDEC_OUT *o, char *err, int errlen)
{
	int r;
	if (!sdec)
		return 0;
	rd_err[0] = 0;
	r = ov->next(sdec, o, err, errlen);
	if (r < 0 && rd_err[0])
		snprintf(err, (size_t)errlen, "%s", rd_err);
	return r;
}

int dv_next(VDEC_OUT *o, char *err, int errlen)
{
	int r;
	if (!dec)
		return 0;
	rd_err[0] = 0;
	r = ov->next(dec, o, err, errlen);
	if (r < 0 && rd_err[0])
		snprintf(err, (size_t)errlen, "%s", rd_err);
	return r;
}

int dv_seek(long ms)
{
	if (sdec)
		ov->seek(sdec, ms);
	return dec ? ov->seek(dec, ms) : 0;
}

void dv_close(void)
{
	if (dec)
		ov->close(dec);
	if (sdec)
		ov->close(sdec);
	dec = sdec = 0;
	source_close();
	unload();
}

int dv_is_open(void)
{
	return dec != 0;
}

const char *dv_version(void)
{
	return ov ? ov->version : "";
}
