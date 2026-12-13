/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * JUNK.PRG (tests/hatari/libfail.py --junk): free memory filled with a
 * pattern before EVideo starts, as a real Atari's memory holds what came
 * before (a reset keeps it; Hatari starts from zeros), so that a value
 * read before it is set shows. Run from AUTO; leaves nothing behind.
 */
#include "tos.h"

long nf_on = 1;

int main(void)
{
	long n = (long)Malloc(-1L), i;
	unsigned long *p;
	if (n < 64)
		return 0;
	n -= 32;
	p = (unsigned long *)Malloc(n);
	if (!p)
		return 0;
	for (i = 0; i < n / 4; i++)
		p[i] = 0xA5F00DBAUL ^ (unsigned long)i * 2654435761UL;
	Mfree(p);
	Cconws("JUNK: free memory filled\r\n");
	return 0;
}
