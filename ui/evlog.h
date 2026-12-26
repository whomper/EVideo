/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * evlog.h - evideo.log: what EVideo did (the request to the Gateway, its
 * answer, each video's head, how it ended), through common's conn.c
 * logger as the family's logs are: beside the program, added to across
 * runs, each line with its time and written at once, capped at 256 KB and
 * rolled over to evideo.old (common's). Written only with Options > Write
 * a log checked (LOG=1 in evideo.inf, guidelines 6.5); a crash's report
 * goes in it too.
 */
#ifndef EVLOG_H
#define EVLOG_H

void evlog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void evlog_switch(int on);	/* Write a log checked or not */
void evlog_save(void);		/* what is buffered out, the file closed (at the end) */

#endif
