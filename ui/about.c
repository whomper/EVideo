/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * about.c - EVideo's About box: the family's (common/ui/aboutbox.c), with
 * its status lines (aboutline.c; the guidelines, 1.3): what plays, and the
 * memory.
 */
#include <stdio.h>
#include "ui.h"
#include "aboutbox.h"
#include "aboutline.h"
#include "icon.h"
#include "icon16.h"
#include "icon256.h"
#include "player.h"
#include "prefs.h"

extern const char app_version[];

void dlg_about(void)
{
	static char what[80], mem[80];
	ABOUT a = { "EVideo", app_version, "Videos on every Atari, through the Gateway",
		    { what, mem, 0 }, { 0, 0, 0 },
		    icon_bits, icon16_px, icon16_rgb, icon256_px, icon256_rgb };
	if (player_state() == PS_PLAYING || player_state() == PS_PAUSED)
		snprintf(what, sizeof(what), "Playing  \xF9  through the Gateway at %.24s", prefs_gate());
	else if (prefs_gate()[0])
		snprintf(what, sizeof(what), "Through the Gateway at %.30s", prefs_gate());
	else
		snprintf(what, sizeof(what), "No Gateway given yet: Settings, Gateway");
	about_mem_line(mem, sizeof(mem));
	about_show(&a);
}
