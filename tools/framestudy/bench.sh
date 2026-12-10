#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
# The bench rows of the frame-coding study, one after the other (after make -C tools/framestudy)
R=tools/framestudy/fsrun.py
W=${1:-build/fsr}
run() { python3 $R $W/$1-$2-$3-$4 $1 $2 $3 $4 2>&1 | grep -v "^\s*$"; }
run Falcon-4:256 typical f8 240x135
run Falcon-4:256 heavy f8 240x135
run Falcon-4:256 zoom f8 240x135
run Falcon-4:256 typical f6 240x135
run Falcon-4:256 typical f8 320x180
run Falcon-4:65536 typical tc16 320x180
run Falcon-4:256 typical f8 480x270
run ST:low typical st4 240x135
run ST:low heavy st4 240x135
run ST:mono typical mono 320x180
run ST:mono heavy mono 320x180
