# EVideo

A video viewer for the Atari ST, STE, TT, Falcon and FireBee, written in C for GEM: videos from the
internet in a window, made ready by the AERA Gateway on every Atari, or decoded on the Atari itself on the
fast machines.

**Under design** (phase 0.1): there is no program yet. The design is [docs/DESIGN.md](docs/DESIGN.md).

## The Gateway

EVideo plays through **[AERA-Gateway](https://github.com/whomper/AERA-Gateway)**'s `video` service (port
8780), which fetches the video and sends the Atari the picture in its screen's own format and the sound as
its hardware plays it. On a CT63, FireBee or V4SA it can also play an MP4 itself (Direct).

## Licence

EVideo is free software: you can redistribute it and/or modify it under
the terms of the GNU General Public License as published by the Free
Software Foundation, either version 2 of the License, or (at your option)
any later version. It is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [COPYING](COPYING).

Copyright (C) 2026 AERA | Erez Yaary.

---

Part of **AERA** for Atari: [ECal](https://github.com/whomper/ECal) · [EContact](https://github.com/whomper/EContact) · [EMail](https://github.com/whomper/EMail) · [EFTP](https://github.com/whomper/EFTP) · [EHypView](https://github.com/whomper/EHypView) · [ClaudeST](https://github.com/whomper/ClaudeST) · [EWeb](https://github.com/whomper/EWeb) · [EUpdate](https://github.com/whomper/EUpdate) · [EPDF](https://github.com/whomper/EPDF) · 8-bit: [EDOS](https://github.com/whomper/EDOS) · [EFTP_XL](https://github.com/whomper/EFTP_XL) · Gateway: [AERA-Gateway](https://github.com/whomper/AERA-Gateway)
