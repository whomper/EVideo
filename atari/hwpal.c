/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * hwpal.c - the screen's colour registers by the hardware's index (hwpal.h).
 */
#include "tos.h"
#include "hwpal.h"

/* XBIOS fn(short, short, pointer): VsetRGB 93, VgetRGB 94, EsetPalette 84,
   EgetPalette 85 */
static long xb_wwl(short fn, short a, short b, void *p)
{
	register long r __asm__("d0");
	__asm__ volatile("move.l %4,-(%%sp)\n\tmove.w %3,-(%%sp)\n\tmove.w %2,-(%%sp)\n\tmove.w %1,-(%%sp)\n\t"
			 "trap #14\n\tlea 10(%%sp),%%sp"
		: "=r"(r) : "r"(fn), "r"(a), "r"(b), "r"(p) : TRAP_CLOBBER);
	return r;
}

int hwpal_kind(void)
{
	long v = get_cookie(0x5F56444FL);	/* '_VDO': 2 TT, 3 Falcon in its high word */
	if (v == -1 || v == 0)
		return 0;
	v >>= 16;
	return v == 3 ? 1 : v == 2 ? 2 : 0;
}

int hwpal_get(int first, int n, long *rgb)
{
	int k = hwpal_kind(), i;
	if (k == 1) {
		xb_wwl(94, (short)first, (short)n, rgb);
		return 1;
	}
	if (k == 2) {
		static short tt[256];
		if (n > 256)
			return 0;
		xb_wwl(85, (short)first, (short)n, tt);
		for (i = 0; i < n; i++) {
			long r = (tt[i] >> 8) & 15, g = (tt[i] >> 4) & 15, b = tt[i] & 15;
			rgb[i] = (r * 17) << 16 | (g * 17) << 8 | b * 17;
		}
		return 1;
	}
	return 0;
}

int hwpal_set(int first, int n, const long *rgb)
{
	int k = hwpal_kind(), i;
	if (k == 1) {
		xb_wwl(93, (short)first, (short)n, (void *)rgb);
		return 1;
	}
	if (k == 2) {
		static short tt[256];
		if (n > 256)
			return 0;
		for (i = 0; i < n; i++) {
			long c = rgb[i];
			tt[i] = (short)(((c >> 20) & 15) << 8 | ((c >> 12) & 15) << 4 | ((c >> 4) & 15));
		}
		xb_wwl(84, (short)first, (short)n, tt);
		return 1;
	}
	return 0;
}
