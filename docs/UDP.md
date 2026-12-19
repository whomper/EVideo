# EVideo over UDP: the design

The design (decided 12 Dec 2026: frames and sound from the Pi to the Atari over UDP on port 8780, TCP the
fallback, the library first; approved 12 Dec 2026, built in the order of 8, the bench first). It extends [DESIGN.md](DESIGN.md) 3, and
changes nothing there for a Gateway or an EVideo that doesn't take part.

## 1. Why

Today the whole stream comes over one TCP connection. On the Atari, TCP costs more than the bytes:

- **The window, not the wire, sets the rate.** TCP sends at most the Atari's receive window per round trip.
  STinG is advised at a window of 4380 bytes (three full frames; the NetUSBee's RTL8019AS ring holds four),
  and its round trip includes the time until STinG's next poll, the Atari's ACK and the Pi's reply.
  4380 bytes over a 100 ms round trip is 43 KB/s, however fast the link, where a 240×144 picture at 12.5
  frames a second needs 55-110 KB/s (FRAMESTUDY.md).
- **A lost frame stops everything behind it.** TCP delivers in order: one lost segment holds every byte after it
  until the Pi's retransmission timer fires (200 ms or more, longer each time). The video then waits with
  data already on the wire: the long waits between reads that EVideo's log gives every 10 s, and frames
  shown late.
- **ACKs are the Atari's work.** Every second segment costs STinG an ACK to build and send, in the same 68030
  time the picture needs.

UDP has no window, no ACK and no in-order wait: the Pi sends at the pace the Atari can take, a lost datagram
costs only itself, and EVideo asks for it again while the video still has time in hand (the stream is
already read seconds ahead). The rate is then bounded by what STinG or MiNTnet can take in a poll, not by a
round trip.

**What is not measured yet.** No one has measured the cost of a datagram received in STinG or MiNTnet on a
stock Falcon or on an accelerated one. Step 1 of the build (8) is that bench: datagrams of 1456 bytes at rising
rates, the rate taken with no loss, and the processor's share, in STinG and MiNTnet on Falcon-4 and ST in
Hatari. Real machines follow through a release and the hub's matrix. If the bench shows no gain over TCP
with the advised window, the note comes back here before anything else is built.

## 2. The packets

The datagrams carry **the stream exactly as today's TCP stream carries it** (DESIGN.md 3.2: `H`, `P`, `V`,
`Q`, `A`, `W`, `E`), cut into numbered pieces at its byte offset. So the reader, the cache, replay and the
Performance window stay as they are. Only the way the bytes arrive changes, and a fallback to TCP simply goes
on from an offset.

A datagram, big-endian:

```
u32 token     the session's (the HTTP answer gives it): anything else is dropped
u32 offset    the first byte's place in the stream
u16 start     where the first stream packet that starts in this datagram starts (0xFFFF: none)
u16 length    the bytes that follow
then length bytes of the stream
```

- **Size:** 12 bytes of head and at most 1456 of stream: 1468 bytes, within one Ethernet frame (1500, less IP's 20
  and UDP's 8) with room for a PPPoE or VPN header, and never fragmented. The length is even, so every piece
  goes on a word boundary.
- **Numbering:** the offset is the number. It never wraps within a video (4 GB).
- **What a frame spans:** a `V` or `Q` frame is 1-35 KB at 240×144 (f8), so 1-25 datagrams. A frame is
  usable once all its bytes are here; `start` lets EVideo find the next packet's start after a gap.
- **Times:** the packets' own (`V`/`Q`/`A` carry the time in ms); the datagram adds none.
- **Keyframes:** a picture with every group (flag 1) is sent as today: the first frame, a palette change, a
  request after a seek. Over UDP there is also a **refresh**, a whole picture on EVideo's request when a frame
  was lost and its resend is too late (3). aeravid takes it as a head bit (as the book's clearing is), the
  codebook's book cleared with it.

## 3. Loss and order

- **The receive ring.** EVideo puts each datagram's bytes at its offset in the stream ring it has today (96-512
  KB, `vidcache.c`), and hands the reader the bytes up to the first gap. A datagram already in place, or
  beyond the ring's end, is dropped. Reordering costs nothing: a later piece waits in its place.
- **A gap** (bytes missing below what has come) is asked for again over the TCP connection, once it is 30 ms
  old (reordering on a home network is shorter), and again every 200 ms while it stays. The Pi keeps the
  last 2 MB it sent (about 20 s at 100 KB/s) to resend from.
- **Too late:** when the picture reaches a frame whose bytes are still missing, EVideo shows nothing new,
  passes over the frames after it whose bytes are here (a delta on a wrong screen would be wrong), and asks for
  a refresh. The next whole picture puts the screen right, and the video goes on from there. The sound goes on
  through a gap with silence, as it does today when it runs short.
- **The book.** A lost `Q` frame can refer to a book entry EVideo doesn't have; the refresh clears the book
  at both ends, so nothing old is referred to again.
- **Where the ring lives:** in TT RAM where there is some (Mxalloc mode 3), as today: the network's bytes go
  through the processor, not the DMA, and only the sound's buffer must be in ST RAM. STinG keeps the
  datagrams it has received in its own memory until EVideo reads them; EVideo reads every turn, as it reads
  TCP today, and the pace (4) keeps STinG's buffer from filling.

## 4. Pace

The Pi sends at a rate, not a window:

- **A start:** 64 KB/s, or what the last video measured on this connection (the request says, `kbs` as today).
- **Bursts:** at most 2 datagrams back to back, then a pause, so the card's ring (4 frames on the NetUSBee) is never
  overrun between two of STinG's polls. The pause after each pair follows the rate (the bytes sent over the rate).
- **The Atari's report** (`R off got lost free`), over the TCP connection twice a second: the stream's offset up
  to which everything is here, the datagrams received since the last, the datagrams lost (a gap's length in
  datagrams, counted once when first asked for) and the ring's free bytes. A gap is asked for (`N off len`)
  30 ms after it shows, and again after twice the time the last gap took to fill (200 ms at least), doubling
  up to 2 s.
- **Adapting:** judged over 40 datagrams or more: one lost at most, the rate rises by a fifth (1.9; none, before:
  a real Falcon's card loses one in thirty or so whatever the rate); more than a tenth lost,
  it halves, at most once a round trip (the losses reported until the Atari has what was sent at the cut are
  the old rate's); between, it holds. 4 KB/s at least, 800 at most (1.7; 290 before). The bytes sent never run further ahead of
  the Atari's offset than its ring's free space. The unacknowledged tail goes again when the Atari's offset
  has stood 1.2 s with nothing after it to show a gap.
- **A slow Atari** shows as loss and a ring that doesn't empty: the rate falls to what it takes. When even the
  lowest rate (4 KB/s) can't carry the frames, the Pi leaves frames out (DESIGN.md 3.4), as it does today.

## 5. Control

- **Start:** EVideo opens its UDP endpoint first (STinG's `UDP_open` to the Pi's address and port 8780;
  MiNTnet's `socket` and `bind` to any port) and reads its local port. It then asks as today, with
  `&udp=PORT`. A Gateway that takes UDP answers with a `X-Video-UDP: TOKEN` header and sends the stream as
  datagrams **from port 8780 to the address the TCP request came from**, at that port. An older Gateway ignores
  `udp` and sends over TCP as today: nothing breaks.
- **The TCP connection stays open** for the session. From EVideo: the reports, the resend asks, the refresh,
  `pause`, `go`, and `tcp` (fall back). From the Pi: `E` (the end or an error) and `W` (working), as packets
  of today's stream.
- **Seek** is a new request, as today; the old session ends with its TCP connection.
- **Pause** is a message, not a stopped reader: the Pi stops sending until `go`. After 10 minutes paused the Pi
  ends the session, as today.
- **NAT:** none. The Atari and the Pi are on the same home network; the Pi sends only to the TCP peer's address.
  A UDP that doesn't arrive (a firewall, or a NAT between them) is the fallback's case (6).

## 6. Fallback to TCP

The stream is one byte sequence, so falling back is going on over TCP from the offset EVideo has, in the same
session, with nothing lost and nothing played twice:

- **No UDP at all:** STinG's `UDP_open` fails (GlueSTiK, an old STiK) or the Gateway is older: TCP from the start,
  as today.
- **Nothing comes:** no datagram within 2 s of the answer. EVideo sends `T off`, and the Pi goes on over TCP from
  there.
- **Loss over a limit:** more than a tenth of the datagrams asked for again in three 5 s spells running. A spell
  with the start, a pause or a turn of 0.5 s or more in it (a dialog, a menu held) isn't judged: what came while
  nothing read is lost at the stack, not on the network. EVideo sends `T off`.
- **The Pi's side:** EVideo's reports stop for 5 s. The Pi ends the session, as a closed TCP connection does today.

EVideo logs each step: UDP or TCP at the start, and why it fell back. The user sees it in the
Performance window (10).

## 7. Security (guidelines 7.3)

- **Home network only:** the TCP request goes through aeragate's rules as today (local addresses only); no
  session, no datagram.
- **No reply to a stranger:** the Pi reads nothing on UDP. Its UDP socket only sends, and only to the address of
  a TCP connection it has accepted, at the port that connection gave. A forged request can't point the stream
  elsewhere, because the address is the connection's own, not a field.
- **No amplification:** the Pi sends only what the session's TCP peer asked for, at the paced rate, and stops
  when the reports stop (5 s). A resend ask is answered at most once per range per 200 ms, inside the same
  rate.
- **The token** (32 random bits a session) lets EVideo drop datagrams that aren't its session's: an old
  session's late ones, or anyone else's. EVideo also drops datagrams not from the Pi's address and port 8780.

## 8. The split

**AERA-Gateway, through EVideo's video files** (`videogate.py`, `aeravid.c`, released by AERA-Gateway first):
- `udp=`, the token, the cutting into datagrams;
- the pacing, the 2 MB kept for resends, and the control messages read from the TCP connection;
- the fallback within the session;
- aeravid's refresh bit.

videogate becomes 1.5. Without `udp=` it behaves as 1.4. (Built 12 Dec 2026: the lines the Atari writes
are `R off got lost free`, `N off len`, `F`, `P`, `G` and `T off`, as videogate.py's head gives them;
test_videogate.py's stand-in Atari checks the stream byte for byte against TCP's, with loss healed, the
refresh, a pause, the fallback, and the end when the reports stop.)

**EVideo on the Atari:**
- the UDP endpoint: STinG's `UDP_open`, the local port read with `CNgetinfo`, and datagrams read one at a time
  with `CNget_NDB`; MiNTnet's `Fsocket`, `Fbind`, `Fgetsockname` and `Frecvfrom`, not waiting;
- the ring by offset, the resend asks, the refresh, the reports;
- the fallback.

**`common/`:** STinG's UDP calls for receiving, and a small UDP endpoint over STinG and MiNTnet, are for
the family (EPlay's radio could take the same). They go to the hub as a patch: today `sting.c` opens UDP and
sends on it, for DNS, but reads no datagrams.

**Order:** the bench (1); then the Gateway's 1.5 and its release; then EVideo's release with the library over
UDP; then the web sources (YouTube and the rest) over UDP, once the library has run on real machines.

## 9. Tests

- **Host** (`make test`): `test_videogate.py` with a stand-in Atari in Python that receives the datagrams:
  - a clean run, byte for byte the TCP stream;
  - 5% and 20% loss, healed by resends;
  - reordering;
  - a too-late gap healed by a refresh;
  - a slow reader: the rate falls, and no more than the ring is sent ahead;
  - nothing received: the fallback goes on over TCP from the offset;
  - wrong-token datagrams ignored;
  - the Pi sends only to the TCP peer, and stops 5 s after the reports stop.
- **The ring by offset** (`test_avs`, or a new `test_udpring` under ASan): pieces in any order, overlaps, gaps,
  beyond the end.
- **Hatari:** FAKESTNG's UDP (it opens and sends today, for DNS) learns to receive and read datagrams, with loss
  and reordering at the bridge (`machines.py`'s `network`). This is a patch for the hub.
  - `play.py` gets a UDP row, clean and lossy, on ST:mono, Falcon-4:256 and TT:ttmed.
  - Its fallback row: a bridge with no UDP.
  - The library over UDP through the stand-in Jellyfin.
- **Speed:** the speed rig's playing stretches on ST and Falcon-4 over UDP against TCP (AESGAP in the commit).
- **The network row:** the hub's matrix on real STinG and MiNTnet (NetUSBee, CT63's, FireBee's), where the
  bench's figures are checked.

## 10. What the user sees (decided 12 Dec 2026)

1. **No setting in the dialog.** UDP is used where it works and TCP where it doesn't; `UDP=0` in EVIDEO.INF turns
   it off, for a network that misbehaves.
2. **The Performance window's footer names the way**, "UDP" or "TCP" (for example "240x144, 239 Col; UDP 64 KB/s,
   top 80; reads 17 ms").
3. **No alert on a fallback:** the video goes on, and the log says why.
