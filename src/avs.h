/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * avs.h - the Gateway's video stream as EVideo reads it (docs/DESIGN.md
 * 3.2): packets out of what the network brought, each checked before it
 * is used (the network is untrusted: guidelines 7.1), and a frame's runs
 * applied to the picture. Portable C: the Atari's player and the host's
 * tests share it; the Atari copies a checked frame with common's
 * vid_frame (vidcopy.S), the host with avs_apply.
 */
#ifndef AVS_H
#define AVS_H

/* the formats, as the head names them */
#define AVS_MONO 1
#define AVS_ST2 2
#define AVS_ST4 4
#define AVS_F6 6
#define AVS_F8 8
#define AVS_TC16 16
#define AVS_C8 108

#define AVS_HEAD_MIN 22		/* the head's fixed part */
#define AVS_TITLE_MAX 120

typedef struct {
	int version, format, w, h, fps100, sound;
	unsigned long rate, duration_ms;
	char title[AVS_TITLE_MAX + 1];
	int upr, gbytes;		/* groups a row, a group's bytes */
} AVS_HEAD;

typedef struct {
	int type;			/* 'H', 'P', 'V', 'A', 'W', 'E', or another (skipped) */
	int flags;
	const unsigned char *body;
	unsigned long len;
} AVS_PKT;

/* the head's sound: its form as the DMA plays it (snd.h's numbers but u8m),
   or u-law, which the Atari expands */
#define AVS_S8M 1
#define AVS_S8S 2
#define AVS_S16S 4
#define AVS_U8M 8
#define AVS_M8M 16	/* G.711 u-law mono (videogate's m8m): expanded to 16-bit stereo here */
#define AVS_M8S 32	/* u-law stereo (m8s) */
#define AVS_P12M 64	/* 12-bit mono (p12m): two samples in three bytes, unpacked to 16-bit stereo here */
#define AVS_P12S 128	/* 12-bit stereo (p12s): a frame in three bytes */
/* the sound's unit (the bytes that hold a whole number of frames: a frame,
   or 12-bit mono's two): its bytes, 0 for none or one EVideo doesn't
   know; and its frames */
int avs_sound_bytes(int sound);
int avs_sound_frames(int sound);
/* an 'A' packet checked against the head (a sound in it, whole frames):
   its time in *ms, its sound's bytes at *d, *n of them. 0, or -1 */
int avs_sound(const AVS_PKT *p, const AVS_HEAD *h, unsigned long *ms, const unsigned char **d, long *n);

/* a group's bytes for a format; 0 for one EVideo doesn't know */
int avs_group_bytes(int format);

/* the next packet whole at buf (n bytes there): its size with its 8-byte
   header, 0 when it isn't all there yet, -1 when it can't be one (odd,
   or longer than max: the stream is broken) */
long avs_next(const unsigned char *buf, unsigned long n, unsigned long max, AVS_PKT *p);

/* the head read: 0, or -1 with what's wrong in why */
int avs_head(const AVS_PKT *p, AVS_HEAD *h, const char **why);

/* a palette packet: its first pen and count, its colours at rgb (3 bytes
   each): 0, or -1 */
int avs_palette(const AVS_PKT *p, int *first, int *count, const unsigned char **rgb);

/* the codebook's groups (Q frames, decided 12 Dec 2026) */
#define AVS_BOOK 4096
/* a frame (V, or the codebook's Q) checked against the picture: every run
   inside it, the body's length exactly its runs' (a Q's every number and
   place inside the book). Its time in *ms. 0, or -1 */
int avs_check_frame(const AVS_PKT *p, const AVS_HEAD *h, unsigned long *ms);

/* a checked frame's runs into the picture's groups (H x upr x gbytes, row
   after row; stride bytes a row). The host's copy, and the Atari's where
   common's vid_frame has no loop for the format */
void avs_apply(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride);

/* the same for f6, where the picture's groups are the screen's 16 bytes:
   each group's six planes, planes 6 and 7 all ones (pens 192-255) */
/* a checked Q frame into the picture: each group the book's (AVS_BOOK
   groups of the picture's bytes: f6's 16), or its bytes, put in the book
   too. The host's copy; the Atari's is common's vid_frame_q */
void avs_apply_q(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride, unsigned char *book);
void avs_apply6(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride);

/* the tiles' frame (T, decided 24 Dec 2026): 8 x 8 tiles in a book of AVS_TILES, each tile 8 rows of one byte a plane
   (planes = gbytes / 2: 4, 6, 8: its bytes, 8 * planes). avs_check_frame checks it (a width and height of
   multiples of 8, every book number inside the book, the length exactly the body's). avs_apply_t: the new tiles
   put in the book (tbook, AVS_TILES x 8 * planes bytes, the caller's), then every tile named drawn into the
   picture's groups (f6: planes 6 and 7 all ones). The host's copy; the Atari's is common's vid_frame_t */
#define AVS_TILES 2048
void avs_apply_t(const AVS_PKT *p, const AVS_HEAD *h, unsigned char *pic, long stride, unsigned char *tbook);

/* the end packet: 0 ended, 1 failed; its text (up to n-1 characters) */
int avs_end(const AVS_PKT *p, char *text, int n);

#endif
