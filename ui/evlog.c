/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * evlog.c - evideo.log (evlog.h) through common's conn.c logger, as
 * EPlay's EPLAY.LOG: conn_log_start's line at the first line of a run,
 * each line then written at once, so that a freeze or a crash keeps the
 * log to its last line.
 */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "ui.h"
#include "conn.h"
#include "crash.h"
#include "plat.h"
#include "evlog.h"
#include "prefs.h"

extern const char app_version[];

static int on, ready;

static void start(void)
{
	char v[24];
	if (ready)
		return;
	ready = 1;
	snprintf(conn_logfile, sizeof(conn_logfile), "%sevideo.log", app_dir());
	crash_report = conn_log_append;		/* (a crash's report in evideo.log) */
	conn_log_size = pf_handle_size;		/* (the cap's size from the open file) */
	snprintf(v, sizeof(v), "EVideo %s", app_version);
	conn_log_start(v);
}

void evlog_switch(int yes)
{
	on = yes;
	if (on)
		return;			/* (the file begun at its first line) */
	conn_log_flush();
	conn_logfile[0] = 0;
	crash_report = 0;
	ready = 0;
}

void evlog(const char *fmt, ...)
{
	char line[300];
	va_list ap;
	if (!on && !(nf_on && nf_log))
		return;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	if (!on) {
		/* (the rigs' with LOG=0: the lines on the emulator's console, not
		   written to a disk; the EtherNEC rig's floppy stalled a turn up to
		   2 s at each write) */
		char nl[310];
		snprintf(nl, sizeof(nl), "EVLOG %s\n", line);
		nf_debug(nl);
		return;
	}
	start();
	conn_log("EVideo", " -- ", line, (long)strlen(line));
}

void evlog_save(void)
{
	if (ready)
		conn_log_flush();
}
