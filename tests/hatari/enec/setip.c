/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * SETIP.PRG: for tests/hatari/enec.py alone, in AUTO after STING.PRG: STinG's
 * EtherNet port given the rig's address (wire.py's ATARI, 192.168.77.20/24)
 * and turned on, as STinG's Ports CPX would set it on a real machine.
 */
#include "tos.h"

long sting_call(void *fn, const short *args, long nwords);
long nf_on = 0;

typedef struct { char magic[10]; void *get_dftab, *etm_exec, *cfg, *basepage; } DRV_LIST;
typedef struct { const char *module, *author, *version; void *fn[48]; } TPL;
#define T_ON_PORT 27
#define T_CNTRL_PORT 36

static void put_long(short *a, u32 v)
{
	a[0] = (short)(v >> 16);
	a[1] = (short)v;
}

static short cntrl(TPL *t, const char *port, u32 arg, short code)
{
	short a[5];
	put_long(a, (u32)port);
	put_long(a + 2, arg);
	a[4] = code;
	return (short)sting_call(t->fn[T_CNTRL_PORT], a, 5);
}

int main(void)
{
	static const char port[] = "EtherNet";
	DRV_LIST *d = (DRV_LIST *)get_cookie(0x5354694bL);	/* 'STiK' */
	TPL *t;
	short a[2];
	if (!d) {
		Cconws("SETIP: no STinG\r\n");
		return 1;
	}
	put_long(a, (u32)"TRANSPORT_TCPIP");
	t = (TPL *)sting_call(d->get_dftab, a, 2);
	if (!t) {
		Cconws("SETIP: no TCP/IP layer\r\n");
		return 1;
	}
	cntrl(t, port, 0xc0a84d14UL, ('G' << 8) | 'H');	/* 192.168.77.20 */
	cntrl(t, port, 0xffffff00UL, ('G' << 8) | 'L');
	put_long(a, (u32)port);
	sting_call(t->fn[T_ON_PORT], a, 2);
	Cconws("SETIP: EtherNet 192.168.77.20 on\r\n");
	return 0;
}
