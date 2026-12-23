/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vidcache.h - the video kept in memory as it came (docs/DESIGN.md 4,
 * decided 6 Dec 2026): the stream's frames and its end, in chunks of TT
 * RAM where the machine has it, else ST RAM, so that a jump back (10 s,
 * or a place on the strip) plays from memory at once, without asking the
 * Gateway again; once the whole video is in, it plays as a file would.
 *
 * The frames are kept in the order they came, each whole in one chunk, by
 * a position that only grows (the bytes taken since the reset). Each
 * frame's time is the video's own (ms from its start, not the request's).
 * Every few seconds of playing the player keeps its picture as it is
 * (vc_snap): a jump goes to the last kept picture at or before its place
 * and plays the frames from there on to it, without showing them.
 *
 * A share of the memory, never all (the budget, vc_reset): over it, the
 * oldest chunk before the place being played goes, and the pictures kept
 * in it; when nothing before it can go, vc_put says no and the player
 * leaves the network to wait. Portable C: the host's tests (tests/host)
 * run it with malloc.
 */
#ifndef VIDCACHE_H
#define VIDCACHE_H

#define VC_CHUNK (64L * 1024)	/* a chunk's bytes (a larger packet: a chunk of its own) */
#define VC_CHUNKS 1024		/* the most chunks: 64 MB */
#define VC_SNAPS 64		/* the most pictures kept (5 min at one each 5 s) */
#define VC_SNAP_MS 5000UL	/* a picture kept each 5 s of playing */
#define VC_NONE 0xFFFFFFFFUL	/* no time */

/* the memory: alloc gives n bytes (0 when there is none), release takes
   them back. The Atari's: common's bigbuf (TT RAM, else ST RAM) */
void vc_setup(void *(*alloc)(long n), void (*release)(void *p));

/* empty, for a new stream starting at from_ms in the video; budget: the
   bytes it may take, chunks and pictures together */
void vc_reset(long budget, unsigned long from_ms);
void vc_free(void);		/* empty, and all of it given back */

/* a whole packet (its 8-byte header and body, n bytes) at the end; ms
   the frame's time (VC_NONE for a packet that isn't a frame). 0, or -1
   when there is no room yet (the place played keeps what is after it),
   or -2 when nothing is kept and no memory comes for it (never room) */
int vc_put(const unsigned char *pkt, long n, unsigned long ms);

/* the packet at pos: its bytes in *p, contiguous, and its size; 0 when
   none has come there yet, -1 when pos has gone (or isn't one) */
long vc_get(long pos, const unsigned char **p);

/* the place being played: what is before it may go when room is wanted */
void vc_playing(long pos);

/* the picture as it stands after the frame at ms, the next packet at pos:
   kept, its bytes copied (n of them); 0, or -1 (no room: not kept) */
int vc_snap(long pos, unsigned long ms, const unsigned char *pic, long n);
/* the same with the palette packet (its 8-byte header and body, pn bytes) the picture was shown in: kept after
   it, in the picture's memory (a palette for each scene: a jump goes back to the colours it had) */
int vc_snap_pal(long pos, unsigned long ms, const unsigned char *pic, long n, const unsigned char *pal, long pn);
/* the palette packet kept with a picture (a vc_find's or vc_snap_get's *pic), its size in *pn; 0 (*pn 0) when
   it has none */
const unsigned char *vc_pal(const unsigned char *pic, long *pn);
/* 1 when a picture is due: none kept yet, or VC_SNAP_MS since the last */
int vc_snap_due(unsigned long ms);

/* the pictures kept, oldest first (for a file saved: its K packets) */
int vc_snaps(void);
int vc_snap_get(int i, long *pos, unsigned long *ms, const unsigned char **pic, long *n);

/* where a jump to ms starts: the last picture kept at or before it (*pic
   its bytes, *pos the packet after it, *at its time), or the stream's
   start where it is still here (*pic 0: its first frame is whole). 0, or
   -1 when ms is outside what is kept (before it, or not come yet) */
int vc_find(unsigned long ms, long *pos, unsigned long *at, const unsigned char **pic);

long vc_start(void);		/* the first position still here */
long vc_end(void);		/* the position after the last packet */
unsigned long vc_first_ms(void);	/* the earliest time a jump can go to (VC_NONE: none) */
unsigned long vc_last_ms(void);		/* the last frame's time (VC_NONE: none) */
int vc_whole(void);		/* 1: the whole video, from 0 to its end packet, is here */
void vc_ended(void);		/* the stream's end is here (its packet put) */
long vc_bytes(void);		/* the memory it takes */
long vc_budget(void);
int vc_tt(void);		/* 1 when a chunk is in TT RAM (the Atari's: bigbuf says) */
void vc_set_tt(int tt);

/* a join (Auto's change of size or rate, decided 7 Dec 2026): the stream
   from pos on is another, from ms on; nothing before it is a place to
   jump to (its pictures are another size), and the pictures kept before
   it go */
void vc_floor(long pos, unsigned long ms);

#endif
