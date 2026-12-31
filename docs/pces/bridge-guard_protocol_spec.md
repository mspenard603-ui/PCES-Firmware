# Bridge guard: repeaters that stop relaying floods bridged in from far away

Status: built 2026-12-28 in PCES-Firmware (`src/helpers/BridgeGuard.{h,cpp}`, hooks in
`examples/simple_repeater/MyMesh.cpp`, host test `test/pces/test_bridgeguard.cpp`), not yet on a device
or in a release (replayed on four days of recorded traffic). Off by default. Written so it could go to MeshCore upstream unchanged, since nothing
in it depends on PCES.

For operators: [`bridge-guard_using.md`](bridge-guard_using.md) (turning it on, checking it, choosing the limits).

## The problem

On 2026-12-26 and 27 someone bridged a Florida mesh into the New Hampshire Seacoast over the
Internet. A transmitter near Stratham played Florida packets onto the air. NH-STRATHAMHILL (BB8D)
heard them and, as any repeater would, flooded them into the local mesh. Every repeater after it did
the same.

What one station (tank, Manchester) recorded:

- **Volume:** 866 bridged floods, every path with the same pair FBC9 → BB8D, from 12-26 09:45 to the
  end of the record (12-27 22:53). At the peak, 12-27 11:00 – 14:00, they were 8 – 14 % of all floods
  heard. Around Stratham the share was certainly higher, because every Seacoast repeater re-floods each one.
- **What they were:** mostly channel chat (370 of 698 distinct packets in one count), then requests (144),
  direct messages (80), path returns (54), anonymous requests (28) and adverts (9). Median path 11 hops,
  longest 32, 73 with a repeated hop (loops).
- **Where they came from:** the hops before FBC9 are Florida nodes. KN4EHC DeLand Airport is
  29.06 N 81.29 W and HaliMesh is near Daytona Beach, about 1,800 km from Stratham in 2 – 6 links.
- **What it did:** in the same hours NH-PWAY stopped answering this station's logins and requests. NH-PWAY
  sits next to StrathamHill. Floods it relayed fell from the usual 50 – 230 per 3 h to 13 – 25.
  NH-MANCH's busy share rose from 11 – 13 % to 15 – 25 %.
  (CAD was turned on at NH-PWAY and StrathamHill during the event too, so not all of NH-PWAY's
  silence can be pinned on the bridge.)

The transmitter added no hop of its own. To StrathamHill the packets looked like FBC9's own
transmissions, heard directly.

## What exists today, and why it isn't enough

- **Hop limits** (`flood.max`, `flood.max.unscoped`, `flood.max.advert`): bridged paths are long, but so
  are local ones. Half of the local floods tank heard (49.6 % of 29,631) had 8 or more hops, so a
  limit that stops the bridge stops the mesh too.
- **Loop detection** (`loop.detect`): catches the paths with a repeated hop (73 of 698), not the rest.
- **Regions** (transport codes, `region`): a repeater that doesn't allow the wildcard drops every
  unscoped flood. Florida's scoped floods would be dropped by a New England repeater that doesn't
  allow Florida's region, and that is the clean fix where a mesh scopes its traffic. But most traffic
  here is unscoped, and refusing unscoped floods is a mesh-wide policy change, not something one
  repeater owner can do alone.
- **The airtime reserve** (PCES `pces.reserve`): treats the bridged traffic as just more unscoped load.
  It keeps scoped traffic alive under load, but doesn't remove the bridge's share.
- **Signatures:** a bridged advert is a real, correctly signed advert. Nothing about it is forged.

What does give a bridge away: **an advert carries its origin's position and the number of hops it
travelled.** A Florida advert arriving at Stratham after 5 hops has covered 1,800 km in 6 radio
links. No radio path does that.

## The guard

Two rules, both in the repeater, both off by default (`pces.bridge off`).

### Rule 1: a far advert is not relayed

When a flood advert arrives (`onAdvertRecv`, and the forward decision in `allowPacketForward`):

- It needs a position (not 0,0), and this repeater needs its own position (`node_lat` / `node_lon` set).
- `links` = the advert's hop count + 1 (the links from the origin to here).
- If distance(here, origin) > `reach_km` + (`links` − 1) × `link_km`, the advert is **far**. It is
  not forwarded, and it is counted.

The limit allows one long link in a path (`reach_km`, default 400 km), then `link_km` (default 150 km)
for each further link. A flat per-link limit doesn't work. Real single links here run to about 175 km
(Stinson Mountain, NH-Carr, Winslow, and an airborne "VT South ✈️"). Yet the bridge averaged 300 – 370 km
per link, which a flat 300 km limit just misses.

Checked against tank's 4,419 adverts of 2026-12-23 – 27 (2,041 of them from nodes with a known position):

| Limit | Far at tank | Of those, local | At StrathamHill, via FBC9 |
|---|---|---|---|
| flat 300 km/link | 0 | 0 | 6 of 7 |
| 400 + 150 km/link | 11 | **0** | **7 of 7** |
| 400 + 200 km/link | 5 | 0 | 7 of 7 |

Local adverts average 11 km per link (99th percentile 35 km).

### Rule 2: the hops that carry far adverts are learned, and floods through them are not relayed

Far adverts are a small part of a bridge's traffic (9 of 698 here). The chat, requests and messages
carry no position. But they travel the same hops, and those hops can be learned from the far adverts:

- For every far advert, each hop in its path of **2 bytes or more** is noted with the advert's origin
  (4-byte key prefix) and the time.
- For every advert whose origin is within `reach_km` of this repeater (clearly local), each hop in its
  path is noted as **local** (time only). An advert farther away that still fits the allowance (a long
  path) counts neither way: it may be bridged too. Found by the host test: an 11-hop Florida advert
  fits the allowance (2,200 km) and, counted as local, cleared the very hops it came through.
- A hop is **marked** once far adverts from **2 different origins** have come through it within 24 h,
  and it hasn't been in a local advert's path for 24 h. It stays marked for 24 h after the last far
  advert through it. A local advert through a marked hop unmarks it at once.
- The local-hop table must hold every local hop of the last day: one forgotten too early could be
  marked. Tank heard up to 215 distinct local 2-byte hops in a day (305 in four days), so the table
  holds 384. If it still has to forget a hop seen within the day, no new hop is marked until that one
  would have lapsed (`get pces.bridge` says `(local table full: not marking)`); marks already made stay.
  Found by the replay below: with 128 entries BB8D (StrathamHill) was forgotten at tank, marked by
  two Florida adverts that came through it, and 4 local floods were dropped (16:45 – 16:52) before a
  local advert through it unmarked it.
- Adverts without a position are no evidence either way.
- A flood whose path has a marked hop is not forwarded, and it is counted. Direct packets are never
  touched: a direct route names its relays explicitly.

Why it works away from the entry point too: repeaters further in see `… FBC9 BB8D C606`. BB8D and C606
also relay local adverts, so they never get marked. FBC9 and the Florida relays behind it relay
nothing local, so they do.

Why 2 origins: a local node advertising a wrong position (a GPS fix of 0,0 is already ignored; a typo
isn't) makes only its own adverts far. Its neighbors also relay local adverts, so they are never
marked. The bridge here brought in dozens of distinct origins.

Replayed over the same four days, as if tank ran the guard (400 + 150 km/link): every flood tank
heard (first copy, 30,497), with the adverts' own positions, fed in time order through the compiled
`BridgeGuard.cpp` as `MyMesh` calls it (a Python simulation before it gave the same counts):

- Marked: FBC9 and 6B03 on 12-26 at 16:43, D10F and 5F9F at 17:00, 0A83 and E643 at 17:23. The first
  bridged flood was at 09:45; adverts only come every few hours, so learning took 7 hours.
- Of 866 bridged floods, **759 would not have been relayed** (10 far adverts, 749 through a marked hop):
  every one heard after the first mark. The 107 relayed all came before it.
  By type: chat 369 / 426, requests 215 / 234, direct messages 70 / 82, path returns 54 / 61, anonymous
  requests 28 / 35, adverts 12 / 12, responses 8 / 9, ACKs 3 / 7.
- 3 more Florida floods were stopped that didn't come through FBC9: two chat floods (STUART TRON's
  B252, D10F, 6B03) that entered through FB89 and 4BB0, and a HaliMesh advert over 1-byte hops.
- Local floods dropped: **0**. One advert outside the bridge was far: N4SRN MeshTop advertises
  downtown Chicago (41.88, −87.62) and was heard one hop from tank, so its position is wrong. A node with
  a wrong position loses the flooding of its own adverts beyond guard repeaters, nothing else.

1-byte paths: a 1-byte hop is shared by hundreds of nodes, so rule 2 never marks one (the same reason
Commsol's far-apart hop alert ignores them). On a mesh that uses 1-byte path hashes only rule 1 works.
That stops a bridge's adverts, which is still worth having: nodes then don't learn far contacts and
start messaging them.

## Settings and CLI

| Command | Default | |
|---|---|---|
| `set pces.bridge on\|off` | off | both rules |
| `set pces.bridge.reach <km>` | 400 | one long link |
| `set pces.bridge.link <km>` | 150 | each further link |
| `get pces.bridge` (guests too) | | `> on reach=400 link=150 far_adverts=N dropped=N marked=N` (counts since the restart or `pces.bridge.clear`); `(no position set: inactive)` without a position, `(local table full: not marking)` while that holds |
| `pces.bridge.list` | | the marked hops, newest first: `HHHH o=N d=N 3h` (far origins, floods dropped, hours since the last far advert) |
| `pces.bridge.clear` | | forget every marked hop and the counts |

Persisted with the other PCES settings (`/pces_ls`, bytes 8 – 12: on, then reach and link as 16-bit
little-endian; a shorter file from an older build reads as off, 400, 150). With no position set on the
repeater, the guard stays inactive and `get pces.bridge` says so. The marks and counts are RAM only:
a reboot forgets them, as it does the reserve's counters.

## Cost

- **RAM:** a far-hop table of 32 entries (hop 2 B, 2 origins × 4 B, their times 8 B, the mark 4 B,
  a drop count 2 B: 24 B each) and a local-hop table of 384 entries (hop 2 B + time 4 B: 8 B each).
  About 3.8 KB (SenseCAP Solar build: RAM 24.7 % of 230 KB). A full far table drops the hop seen longest ago, never a marked one.
- **CPU:** one distance per flood advert (an equirectangular approximation is plenty at these
  thresholds), and a lookup per 2-byte-or-wider hop per flood forwarded. Comparable to loop detection.
- **Air:** saves it. Nothing is sent.

## What it does not stop

- **A bridge that rewrites paths:** stripping the path, or sending the packets as its own zero-hop
  traffic. A bridge built to evade this can. This stops the plain kind, which is what was seen here.
- **Bridged traffic with no far adverts at all:** if the bridge passes only chat, nothing is learned.
- **Nearby bridges:** under the limits, a bridge across 300 km looks like a long radio path. That is
  harmless to the airtime question, and also undetectable this way.
- **The first hours:** learning waits for adverts (here 7 h). Commsol's far-apart hop alert sees
  the first flood with a 2-byte gap, and a later version could tell repeaters to mark a hop
  (see open questions).

## Open questions

1. **Upstream or PCES only?** Nothing here needs PCES; it would serve the whole mesh best as stock
   MeshCore, next to `loop.detect`. Proposed to MeshCore first, carried in PCES-Firmware meanwhile?
2. **Drop or deprioritize?** Dropping is simplest. An alternative is to send bridged floods only
   when the channel is idle (the reserve's heavy stage). This proposal drops.
3. **Mark by hand:** `pces.bridge.mark <hop>` (24 h) would let an admin act on Commsol's alert straight
   away, without waiting for adverts. It's cheap to add, but it puts a filter in human hands; worth it?
4. **Reporting:** add `far_adverts` / `bridge_dropped` to the load answer (0x1D), so Commsol can chart
   them in Repeaters > PCES? That needs a load answer version 3.
5. **Learning from 1-byte paths:** never, as proposed, or only for a hop whose far adverts outnumber
   its local ones 10 : 1?

## Validation before a release

- Host test (`test/pces/test_bridgeguard.cpp`, passes): the rules on the 2026-12-26/27 positions,
  marking, unmarking, 3-byte and 1-byte paths, lapsing marks, full far and local tables.
- Builds: `heltec_v4_repeater_pces_ota` and `SenseCap_Solar_repeater_pces_ota`, no warnings.
- Replay of tank's four days through the compiled guard (2026-12-28): the counts above; it found the
  local table too small (now 384, with the full-table rule).
- On one repeater, with `pces.bridge on` and `pces.bridge.list` checked daily for a week: no marked
  hop that a local node uses.
