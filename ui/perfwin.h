/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * perfwin.h - View > Performance: EVideo's rows on common's engine
 * (loadwin.h; decided 6 Dec 2026, DESIGN.md 4).
 */
#ifndef PERFWIN_H
#define PERFWIN_H
#include "ui.h"

int perf_open(void);		/* opened, or topped when open */
int perf_message(short *msg);	/* 1 when the message was its own */
int perf_step(void);		/* each turn: 1 when it took the turn (its look, once a second) */
void perf_quitting(void);	/* its place and open kept, for the INF */
int perf_button(const AEVENT *ev, void (*idle)(void), void (*msg)(short *m));

#endif
