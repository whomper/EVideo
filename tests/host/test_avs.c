/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * test_avs: a stream file (what videogate sends after its HTTP head) read
 * as EVideo reads it, every packet checked; the picture after the last
 * frame written out, for test_avs.py to compare with what aeravid sent.
 *
 *   test_avs STREAM PICTURE      exit 0 read to its end, 1 refused (the
 *                                 reason on stderr), 2 the files
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "avs.h"

int main(int argc, char **argv)
{
	FILE *f;
	unsigned char *buf, *pic = 0, *qpic = 0, *book = 0, *tbook = 0;
	int qout = 0;
	long n, at = 0;
	AVS_HEAD h;
	int have_head = 0, frames = 0, ended = 0;
	long sound = 0;
	unsigned long sound_ms = 0;
	if (argc != 3 || !(f = fopen(argv[1], "rb")))
		return 2;
	buf = malloc(64L << 20);
	n = (long)fread(buf, 1, 64L << 20, f);
	fclose(f);
	memset(&h, 0, sizeof(h));
	while (at < n && !ended) {
		AVS_PKT p;
		long k = avs_next(buf + at, (unsigned long)(n - at), 1L << 20, &p);
		const char *why;
		if (k == 0) {
			fprintf(stderr, "a packet cut short\n");
			free(buf), free(pic);
			return 1;
		}
		if (k < 0) {
			fprintf(stderr, "a packet's length can't be\n");
			free(buf), free(pic);
			return 1;
		}
		if (!have_head) {
			if (avs_head(&p, &h, &why)) {
				fprintf(stderr, "%s\n", why);
				free(buf);
				return 1;
			}
			have_head = 1;
			pic = calloc((size_t)h.h * h.upr, (size_t)h.gbytes);
		} else if (p.type == 'P') {
			int first, count;
			const unsigned char *rgb;
			if (avs_palette(&p, &first, &count, &rgb)) {
				fprintf(stderr, "a palette damaged\n");
				free(buf), free(pic);
				return 1;
			}
		} else if (p.type == 'V') {
			unsigned long ms;
			if (avs_check_frame(&p, &h, &ms)) {
				fprintf(stderr, "frame %d damaged\n", frames);
				free(buf), free(pic);
				return 1;
			}
			avs_apply(&p, &h, pic, (long)h.upr * h.gbytes);
			frames++;
		} else if (p.type == 'Q') {
			/* (the codebook's frames: the picture in the screen's groups, f6's 16) */
			unsigned long ms;
			if (!book) {
				qout = h.format == AVS_F6 ? 16 : h.gbytes;
				book = calloc(AVS_BOOK, (size_t)qout);
				qpic = calloc((size_t)h.h * h.upr, (size_t)qout);
			}
			if (avs_check_frame(&p, &h, &ms)) {
				fprintf(stderr, "frame %d damaged\n", frames);
				free(buf), free(pic), free(qpic), free(book);
				return 1;
			}
			avs_apply_q(&p, &h, qpic, (long)h.upr * qout, book);
			frames++;
		} else if (p.type == 'T') {
			/* (the tiles' frames: the picture in the screen's groups, f6's 16, the tiles in their book) */
			unsigned long ms;
			if (!tbook) {
				qout = h.format == AVS_F6 ? 16 : h.gbytes;
				tbook = calloc(AVS_TILES, (size_t)(4 * h.gbytes));
				qpic = calloc((size_t)h.h * h.upr, (size_t)qout);
				if (h.format == AVS_F6) {
					long g;
					for (g = 0; g < (long)h.h * h.upr; g++)
						memset(qpic + g * 16 + 12, 0xff, 4);
				}
			}
			if (avs_check_frame(&p, &h, &ms)) {
				fprintf(stderr, "frame %d damaged\n", frames);
				free(buf), free(pic), free(qpic), free(tbook);
				return 1;
			}
			avs_apply_t(&p, &h, qpic, (long)h.upr * qout, tbook);
			frames++;
		} else if (p.type == 'A') {
			unsigned long ms;
			const unsigned char *d;
			long k2;
			if (avs_sound(&p, &h, &ms, &d, &k2)) {
				fprintf(stderr, "a sound packet damaged, or sound in a stream without\n");
				free(buf), free(pic);
				return 1;
			}
			if (ms < sound_ms) {
				fprintf(stderr, "the sound's time going back\n");
				free(buf), free(pic);
				return 1;
			}
			sound_ms = ms;
			sound += k2;
		} else if (p.type == 'E') {
			char t[100];
			int st = avs_end(&p, t, sizeof(t));
			printf("end %d: %s\n", st, t);
			ended = 1;
		}
		at += k;
	}
	printf("%dx%d format %d, %d frames, sound %d at %lu: %ld bytes, \"%s\"\n", h.w, h.h, h.format, frames, h.sound, h.rate,
	       sound, h.title);
	if (qpic && (f = fopen(argv[2], "wb"))) {
		fwrite(qpic, (size_t)qout, (size_t)h.h * h.upr, f);
		fclose(f);
	} else if (pic && (f = fopen(argv[2], "wb"))) {
		fwrite(pic, (size_t)h.gbytes, (size_t)h.h * h.upr, f);
		fclose(f);
	}
	free(buf), free(pic), free(qpic), free(book), free(tbook);
	return 0;
}
