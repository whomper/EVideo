/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vfile.c - File > Open... and File > Save as... (decided 6 Dec 2026,
 * DESIGN.md 4): the family's file dialog (common's filepick.c, guidelines
 * 5.12; the AES's own selector with "Use the system file selector"), for
 * EVideo's own files (.evd: the stream as it came, player.c). The folder
 * last used is kept in the INF.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "alert.h"
#include "filepick.h"
#include "player.h"
#include "prefs.h"
#include "vfile.h"
#include "direct.h"

static const DL_TYPE types[] = { { "EVideo videos", "EVD" }, { "All files", "" } };
/* (with Direct here: MP4s too, decoded on this Atari) */
static const DL_TYPE types_dv[] = { { "EVideo videos", "EVD" }, { "MP4 videos", "MP4" }, { "All files", "" } };
static const FP_SPEC open_spec = { "Open a video", "Open", "No folder opened from yet", "EVIDEO", types, 2 };
static const FP_SPEC open_spec_dv = { "Open a video", "Open", "No folder opened from yet", "EVIDEO", types_dv, 3 };
static const FP_SPEC save_spec = { "Save the video as", "Save", "No folder saved to yet", "EVIDEO", types, 1 };

static char picked[FP_PATH + 16];

static void took(const char *path)
{
	if (!picked[0] && path[0] && path[strlen(path) - 1] != '\\')
		snprintf(picked, sizeof(picked), "%s", path);
}

/* the folder of a path, with its '\' */
static void folder_of(const char *path, char *dir, int n)
{
	const char *b = strrchr(path, '\\');
	snprintf(dir, (size_t)n, "%.*s", b ? (int)(b - path + 1) : 0, path);
}

/* the dialog's folder and its Folders pop-up: the one last used */
static char (*start(char *dir))[FP_PATH]
{
	char (*recent)[FP_PATH] = calloc(FP_RECENT, FP_PATH);
	if (!recent) {
		alert(1, "[1][Not enough memory for the dialog.][ OK ]");
		return 0;
	}
	snprintf(dir, FP_PATH, "%s", prefs_folder());
	if (dir[0])
		snprintf(recent[0], FP_PATH, "%s", dir);
	filepick_system = (short)prefs_sysfsel();
	return recent;
}

void vfile_open(void)
{
	char dir[FP_PATH], (*recent)[FP_PATH] = start(dir);
	if (!recent)
		return;
	picked[0] = 0;
	nf_debug("EVIDEO open dialog\n");	/* (the rigs) */
	filepick_run(dv_capable(0) ? &open_spec_dv : &open_spec, dir, recent, took, 0);
	free(recent);
	if (!picked[0])
		return;
	folder_of(picked, dir, sizeof(dir));
	prefs_set_folder(dir);
	player_open_file(picked);
}

/* the name proposed: the video's title, its letters and digits, 8 at most */
static void proposal(char *name, int n)
{
	const char *t = player_title();
	int k = 0;
	for (; *t && k < 8 && k < n - 5; t++) {
		char c = *t;
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
			name[k++] = c;
	}
	if (!k)
		k = snprintf(name, (size_t)n, "video");
	snprintf(name + k, (size_t)(n - k), ".evd");
}

void vfile_save(void)
{
	char dir[FP_PATH], name[FP_NAMEW + 1], path[FP_PATH + FP_NAMEW], (*recent)[FP_PATH];
	if (!player_can_save())
		return;
	recent = start(dir);
	if (!recent)
		return;
	proposal(name, sizeof(name));
	nf_debug("EVIDEO save dialog\n");
	if (filepick_save(&save_spec, dir, recent, name, (int)sizeof(name), path, (int)sizeof(path), 0)) {
		folder_of(path, dir, sizeof(dir));
		prefs_set_folder(dir);
		player_save(path);
	}
	free(recent);
}
