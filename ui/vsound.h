/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vsound.h - the video's sound (DESIGN.md 7) on common's sound layer
 * (snd.h, snd_open_raw: a ring in the DMA's own form, which the Gateway
 * sends ready): the qualities this machine plays, the sound taken while a
 * video plays and given back, the ring written from the video kept in
 * memory, and the DMA's place as the video's clock.
 */
#ifndef VSOUND_H
#define VSOUND_H

/* Settings' Quality, as the Gateway is asked for it (videogate's snd=) */
/* Settings' Quality, as the Gateway is asked for it (videogate's snd=), the
   pop-up's order: Compact (G.711 u-law, a byte a sample, played as 16-bit
   stereo: 16-bit's range at 8-bit's bytes) first, where 16-bit plays */
enum { VQ_C1M12, VQ_C1M25, VQ_C1S25, VQ_8M12, VQ_8M25, VQ_8S12, VQ_8S25, VQ_16S12, VQ_16S25, VQ_16S49, VQ_N };

void vs_setup(void);		/* once at the start: what the machine plays */
void vs_exit(void);		/* at the end: everything given back */
int vs_machine(void);		/* 1: this Atari has sound EVideo plays */
const char *vs_label(int q);	/* the Quality pop-up's words ("8-bit mono, 12.5 kHz") */
int vs_offered(int q);		/* 1: this machine plays q */
/* q, or this machine's default where q isn't offered (-1: none chosen):
   Compact mono, 12.5 kHz where 16-bit plays (a Falcon, the FireBee, decided
   9 Dec 2026), else 8-bit mono, else the first offered */
int vs_quality(int q);
/* an older Gateway refused Compact (400 on snd=m8m): asked for 16-bit
   stereo at the same rate from now on; 1 when that changes the request */
int vs_compact_refused(void);
int vs_compact_asked(void);	/* 1: the request asks for Compact */
/* the request's part (videogate's snd=, with its &), "" for none: Sound
   off in Settings, or no sound on this machine */
const char *vs_request(void);
/* Direct's rate (its sound decoded here, 16-bit stereo): Settings'
   Quality where it is 16-bit, else this machine's 16-bit at 25 kHz, at 49,
   at 12.5; 0 where none is (Sound off, or no 16-bit sound here) */
long vs_rate16(void);

/* a video's head says its sound: the ring opened, the sound taken; 0:
   none here (the 200 Hz clock then), with why said once in the status */
int vs_open(int kind, long rate, unsigned long from_ms);
void vs_close(void);		/* stopped, the ring and the sound given back */
int vs_on(void);		/* 1: the sound is the clock */
int vs_playing(void);		/* the DMA started */
/* bytes of an 'A' packet's sound into the ring: how many it took */
long vs_write(const unsigned char *d, long n);
long vs_bytes_frame(void);	/* the sound's bytes a frame */
long vs_rate(void);
void vs_play(void);		/* the DMA started, the clock from from_ms */
unsigned long vs_ms(void);	/* the video's time the sound has reached */
long vs_ahead_ms(void);		/* the sound written ahead of the DMA */
void vs_pause(void);
int vs_resume(void);		/* 0: another program has the sound now */
void vs_poll(void);		/* each turn: the XBIOS's sound alone (the FireBee) */
long vs_underruns(void);
/* the volume (common's, snd.h: 0 silent to SND_VOL_MAX): the hardware's
   share set while the sound is taken, the rest on the samples as they
   are written */
void vs_volume(int v);

#endif
