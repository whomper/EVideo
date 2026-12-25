# Notes for working on EVideo

EVideo is one of the AERA Atari apps (ECal, EContact, EMail, EFTP, EHypView, ClaudeST, EWeb, EPDF, EPlay, EVideo). They are meant to
look and behave as one family.

## For every AERA app

These come from AERA-Atari's repo template and are the same in every app's CLAUDE.md.

- **Follow the AERA Atari app guidelines** ([ATARI-APP-GUIDELINES.md](https://github.com/whomper/AERA-Atari/blob/main/standards/ATARI-APP-GUIDELINES.md)). Pay most
  attention to:
  - About box
  - family shortcuts
  - PRG/ACC rules
  - context menus
  - VA_START, help, alerts
  - INF location

  When a change touches one of these, do it the guideline's way, even if the old code here did it
  differently.
- **Never build a window, dialog or menu from the guidelines' words alone** (decided 9 Nov 2026): open the
  family's real one in Hatari and copy its code (guidelines 5.6). A mock-up for the owner is a Hatari shot of the
  real thing changed, never a drawing.
- **Speed is set by the stock machines** (decided 26 Oct 2026; the guidelines' "Speed"): an 8 MHz ST
  and a stock Falcon (`ST`, `ST-1`, `Falcon-4`), not an accelerated one. Design and code for them: draw only
  what changed, keep the 68000's slow operations out of inner loops, do work once. A change to
  drawing, a loop over the data or the start gives its `AESGAP` stretches on `ST` and `Falcon-4`,
  before and after, in its commit message. A GEM release passes the speed rig within the
  guidelines' times.
- **A new capability goes to the hub first** (decided 5 Nov 2026; guidelines 1.2): before building anything the family might share (a keyboard, a dialog, a format, a protocol, a helper, a setting), ask the hub whether `common/` has it or should get it. Never write your own copy.
- **Shared code lives in [AERA-Atari](https://github.com/whomper/AERA-Atari).** Files under `common/` come from it. Change them
  there, not here, and pull them in with `tools/sync-common.sh`. A fix made only in this repo will drift
  again.
- **Build and test before every push:** `make` with no warnings and `make test`, plus this repo's
  own checks (below): `make itest` when network code changed, the Hatari rigs in `tests/hatari/` when
  the GEM side changed.
- **The help file is up to date before every release** (decided 12 Dec 2026; guidelines 1.2, the gate's
  step 1): docs/GUIDE.md and docs/front.json checked against the candidate (every menu item, key,
  Settings row, INF key and alert, with the words on screen), and the candidate's message to the hub
  says so with the commit; no go without that line.
- **Versions and releases:** `VERSION` changes only in a release commit. A release: `tools/bump.py`,
  commit, push, then run the Release workflow on `main` with the notes (or push a tag `vX.Y` made with
  `git tag -a`); it tests, builds, tags vX.Y and publishes each file and the zip as a GitHub Release.
  A build must leave every tracked file unchanged and shows the version in `VERSION` as it is (there is
  no `-dev` label). Don't
  commit built programs, help files or certificates (`binary/`, `dist/`). Never reuse a number.
- **Only formal releases leave the build machine.** The owner gets vX.Y releases made by the Release workflow from
  `main`, nothing else: no test builds, no CI artifacts, no builds from a branch.
  Work lands on `main`; to try a fix on real hardware, release it. If a release doesn't work, fix
  forward: a new release with the next number, before any other work; never a rollback (decided 7 Nov 2026).
- **Fewer releases, each carrying more** (decided 26 Nov 2026; guidelines 1.2): no release for every single
  fix or feature. Changes gather on `main` and go out together when a body of work is complete, as one
  candidate through the gate and the hub's family check. Only a data-loss, security or crash fault goes
  out on its own at once, with only that fix. Nothing known is left in a queue behind a release: a
  candidate takes every known fault and pending item this session can finish within a few days, and its
  message to the hub lists what was left out and why (the hub checks that list before its go).
- **A feature ships whole** (decided 6 Dec 2026; guidelines 1.2): a body of work is never split across
  releases to get part of it out sooner, and no session proposes such a split. A feature goes out complete,
  with the fixes made meanwhile, in one release; only a data-loss, security or crash fault still goes out on
  its own.
- **Releases go out without asking the owner** (decided 23 Oct 2026; guidelines 1.2). Release when
  a body of work on `main` is ready:
  - this repo's checks pass;
  - the rigs this file asks for pass (on EmuTOS where the session has nothing else).

  Then give the owner the link in one line, with anything the owner has to do, and send the hub the link. The
  hub's checks (real TOS and NVDI, the configurations of AERA-Atari's standards/TEST-MATRIX.md) follow
  the release; a fault they find is fixed forward by a new release that comes before any other work.
  The owner's decisions still go to the owner first.
- **Who decides what** (decided 31 Oct 2026; the guidelines' "Who decides what"). The owner's part, put
  to the owner before the work as a decision with a short context:
  - new programs and ideas, their core capabilities, and how they work with the other programs;
  - the user experience: the look, the layout, the way through a task, the words, the icons, the
    defaults;
  - phases: work stays inside the approved phase; at its end, one phase report (what it set out
    to do, what was done with the release links, what is left, the next phase as a proposal), and
    the next phase starts when the owner says so;
  - priorities and conflicts between programs or sessions (through the hub, with its options and
    recommendation);
  - packages on the Pi and ports.

  How it is made is the team's, without asking: code, structure, shared code, tests, measurements,
  fixes, docs and releases inside an approved phase.
- **Messages to the owner** (decided 12 Dec 2026; the guidelines' "Messages to the owner"): only when a
  milestone is reached (a release out, a phase done, a body of work finished), an analysis has reached its
  conclusion, or the owner has a decision to make. No intermediate steps or progress logs; work between
  milestones goes to the hub. A turn that reaches none of these (a rig ended, a message read) ends with no
  text at all: no "still running" or "nothing needs your decision" line, never the same status twice.
- **Only the hub tests interdependency and the family** (decided 8 Nov 2026). An app's own tests run the
  app alone: no other AERA program or accessory loaded, started or fetched for it (`getrelease.py`,
  `machines.py accs()` and `acc_all.py` stop outside AERA-Atari). What it does with another program is
  tested against a stand-in this repo owns; the real programs together are the hub's family checks.
  The app does test its own gateway code, from its `gateway/` copy (guidelines 1.2).
- **Every new source file starts with the SPDX line and copyright** (see any `.c` file); a generator
  writes them into the files it makes.
- **The name** reads "AERA | Erez Yaary" wherever it is given: copyright lines
  (`Copyright (C) 2026 AERA | Erez Yaary`), the About box, the help file's `@author`, the docs, and as
  the author of every commit: `git commit --author="AERA | Erez Yaary <yaary@me.com>"`, with Claude as
  the signing committer, so GitHub shows the commits as Verified (AERA-Atari,
  `standards/GITHUB-IDENTITY.md`).
- **The owner is not named as the one who asked or decided** anywhere on GitHub: release notes,
  commit messages, comments, docs, code comments, this file. Write "decided 22 Nov 2026" or what the
  program does and why, never "the owner asked" or "the owner, <date>" (AERA-Atari, `standards/GITHUB-IDENTITY.md`).
  The author and copyright lines keep "AERA | Erez Yaary". Old text is cleaned when next touched.
- **Never commit:**
  - real addresses from the owner's network: use `192.168.1.x`, `PI_IP`, `ATARI_IP`
  - passwords, session keys, `.KEY` / `.INF` files from a test run
  - photos that still carry EXIF/GPS data
  - anything the owner provides: the owner's files, logs, screenshots, share links or file IDs, measurements
    of the owner's machines, and no quote of the owner's words (`standards/GITHUB-IDENTITY.md`, Commits: a reported fault
    becomes a case made from scratch; a decision is written as "decided <date>" and what it is)
- **README:** keep the section order from the template (Highlights, Getting started, How it reaches the
  servers, Building, Source, Tests, License, family footer). Use US English (guidelines 1.8, decided 25 Dec 2026).

## EVideo

- **What it is:** the family's video viewer (decided 5 Dec 2026): through the Gateway's `video` service on
  every machine (port 8780, yt-dlp and ffmpeg on the Pi), and Direct (decoded on the Atari) on the CT63,
  FireBee and V4SA. The design is [docs/DESIGN.md](docs/DESIGN.md); the phase plan is its section 9.
- **Phase 0.1:** design, repo and mock-ups only. Nothing is built until the hub has answered the design.
- **The Gateway service is EVideo's** (`video/videogate.py`, `video/aeravid.c` and their tests): EVideo
  decides its protocol; AERA-Gateway's session takes it with `tools/sync-video.sh` at a named EVideo commit,
  installs and releases it. Never push to AERA-Gateway.
- **The measurements behind it:** AERA-Atari's `common/tests/vidbench` (videnc.py is the reference encoder
  the Gateway's output is checked against).
- **Sound is EPlay's code through `common/`**, never copied from EPlay.
- **Test clips** (Blender's CC-BY films, as vidbench's) are fetched into `build/`, never committed.
- **Tests:** `make test` (the stream's reader under ASan, aeravid against videnc.py byte for byte,
  videogate with a stand-in yt-dlp; needs ffmpeg, numpy, Pillow). The Hatari rig, after `make`:
  `python3 tests/hatari/play.py WORK MACHINE` plays a test card through the real videogate and FAKESTNG
  (ST:mono, Falcon-4:256, Falcon-4:16, TT:ttmed pass). The UDP way's rate and loss: `tests/hatari/enec.py`
  (real STinG on the EtherNEC rig) and `tests/hatari/mintnet.py` (MiNTnet in ARAnyM, common's `aranym/run.py --inet`); both need root. The speed rig: `make PROFILE=20
  build/atari-prof/evideo.prg`, then `python3 tests/hatari/speed.py WORK ST` and `... Falcon-4` (the
  AESGAP figures a drawing or player change gives in its commit message).
- **Frames on the Atari are copied by common's vid_frame and vid_frame6** (vidcopy.S); avs.c's `avs_apply`
  and `avs_apply6` are the host's copies, for the tests.
