# Standby repeaters: a backup that relays floods only when its primary fails

Status: built 2026-12-28 in PCES-Firmware (`src/helpers/StandbyWatch.{h,cpp}`, hooks in
`examples/simple_repeater/MyMesh.cpp`, host test `test/pces/test_standby.cpp`, replay tool `tools/standby/`),
not yet replayed on recorded traffic, on a device or in a release. Off by default. Written so it could go to
MeshCore upstream unchanged, since nothing in it depends on PCES. Figures marked *example* are starting points
to tune on real traffic, not measurements.

## The problem

A site that matters (a hilltop, a hub between two meshes) is a single point of failure. A second
repeater next to it is the obvious backup, but two repeaters relaying the same floods from the same
place cost twice the airtime: each flood goes out twice, the two copies collide with each other and
with everything around them, and the mesh's busy share rises with nothing gained while the first
repeater works.

What the owner wants is a **hot standby**: the backup listens all the time, relays no floods while the
primary is doing its job, and takes over by itself when the primary fails or fades. The decision has to
be made in the standby's own firmware. Switching it on remotely (an admin login and a `set` command
from Commsol or a phone) needs a working path to the standby, and the failure that made it necessary
may be the one that broke that path.

## What exists today, and why it isn't enough

- **`set repeat off`** (`disable_fwd`): stops all relaying, direct packets included. It's a manual switch
  and needs someone to turn it back on.
- **The airtime reserve** (`pces.reserve`): a high reserve (95 %) looks like a standby, but isn't one.
  It never drops scoped floods or direct packets, and it drops unscoped floods only once the channel's
  load passes the free share (5 % at 95; heavy sources from 2.5 %). On a quiet channel a repeater at
  `pces.reserve 95` relays every flood.
- **Remote management** (Commsol): can see the primary fail and reconfigure the backup, but only over
  the mesh, and only with someone or something watching.

## The design

One repeater is set as the **standby** of another, its **primary**, by the primary's public key. The
primary is unchanged: it runs any firmware and knows nothing of the standby. Everything below happens
in the standby, from what it hears. **Nothing is sent** to check on the primary.

### States

| State | Floods relayed | Direct packets |
|---|---|---|
| `standby` | none of the held-back class (`pces.standby.floods`) | relayed as normal |
| `active` | as with no standby setting: every other rule (hop limits, loop detection, bridge guard, reserve) applies | relayed as normal |

Direct packets are always relayed. A direct packet names its relays, so one that names the standby was
routed through it on purpose. Few will: routes are learned from flood paths, and a standby relays no
floods, so it rarely ends up in a new route. Routes learned while it was active keep working when it
goes back to standby.

`pces.standby.floods` chooses what standby holds back:

- `all` (default): every flood.
- `unscoped`: only unscoped floods (no region code, or the wildcard). Scoped traffic, which a mesh
  scopes because it matters, still gets two relays.

In `standby` the held-back floods are refused in `allowPacketForward`, after the hop-limit and region
checks and before loop detection, the bridge guard and the reserve (so their counters count only what
the standby would really have sent).

### Fails open

The standby starts **active**: after a reboot, after the setting is first made, and whenever it has never
heard the primary. It goes to `standby` only once the primary has been proven healthy (below). The reason
is the asymmetry of the two mistakes: a standby wrongly active costs duplicate relays, which is
what the mesh had without this feature; a standby wrongly quiet leaves a hole in coverage.

### Health signals

Three signals, all from packets the standby already receives (`logRx()` sees every packet, duplicates
included, before routing).

**1. Relay ratio (the main signal).** For each flood the standby hears **not** from the primary, it waits
`pces.standby.window` (default 4 s, *example*) for a copy relayed by the primary: the same packet hash
(`calcPacketHash`, which leaves the path out), with the primary as the copy's sender (`path[hops-1]` equal
to the primary's path hash at the packet's width). Each flood is then counted as *relayed* or *missed*.

A primary never relays every flood the standby hears: it may not hear some of them, and its own hop
limits, loop detection, region policy and reserve drop others. So the ratio is compared with the
primary's own **baseline**, learned while it is healthy:

```
R_base  = relayed / heard, exponentially aged, half-life 48 h, updated only in `standby`
          (or while active after the primary is proven healthy again)
R_now   = relayed / heard over the last N floods (N = pces.standby.floods_n, default 20, example)
failing = heard >= N and R_now < R_base * pces.standby.ratio  (default 0.5, example)
```

This signal counts only when there is traffic. A quiet night, with nothing to relay, is not a failure;
"no packet from the primary for X minutes" would trip on every quiet night.

**2. Link margin.** The standby's link stats ([`link-stats_protocol_spec.md`](link-stats_protocol_spec.md)) already hold the primary's
SNR mean and standard deviation from every packet it sends. The margin, as PCES scores links, is

```
margin = mean - sd - limit(SF)      # limit: -7.5 dB at SF7, 2.5 dB lower per SF step, -20 dB at SF12
failing = margin < pces.standby.margin (default 0 dB, example) for 15 min, with W >= 3
```

A primary fading into the noise (antenna, cable, water, ice) shows up here before it goes silent. Link
stats need to be on (`pces.linkstats on`); without them this signal is left out.

**3. Advert silence (the backstop).** The time since the primary's last advert, checked by its signature
and timestamp, as every advert is: a replayed old advert has an old timestamp and doesn't count.

```
failing = no advert from the primary for pces.standby.advert hours (default 0 = off)
```

A standby at the same site hears the primary's zero-hop adverts (`advert.interval`), which can be set
minutes to hours apart. Flood adverts default to 47 h, so they alone make a slow backstop.

### Changes of state

| From | To | When |
|---|---|---|
| `active` | `standby` | the primary proven healthy: relay ratio not failing over at least 2N floods, margin not failing, an advert heard, for `pces.standby.recover` (default 2 h, *example*) |
| `standby` | `active` | any signal failing, after a random delay of 0 to 60 s (see below), and only if it is still failing then |

Taking over is fast; standing down is slow on purpose, so a primary that drops in and out doesn't make
the standby flap. The last change, its reason and the time are kept for `get pces.standby`.

The random delay matters when several standbys watch one primary: without it they would all take over in
the same second.

### Resources

- A table of recent floods awaiting the primary's copy: 32 entries of an 8-byte hash and a time, about
  0.4 KB. A flood heard when the table is full pushes out the oldest, which then counts as neither
  relayed nor missed.
- The baseline, the last N outcomes (a bit ring), the counters: a few dozen bytes.
- No flash writes per packet. The settings are in the PCES preference file; the state isn't saved (a
  reboot starts active, by design).

## Settings and CLI

| Command | Default | |
|---|---|---|
| `set pces.standby <key prefix>` / `off` | off | the primary, by 4 or more bytes of its public key (8 hex digits or more) |
| `set pces.standby.floods all` / `unscoped` | all | what standby holds back |
| `set pces.standby.window <s>` | 4 | how long a flood waits for the primary's copy, 1 to 15 s |
| `set pces.standby.ratio <0.1 .. 0.9>` | 0.5 | the share of the baseline below which the relay ratio is failing |
| `set pces.standby.floods_n <n>` | 20 | floods in the current ratio, 10 to 100 |
| `set pces.standby.margin <dB>` | 0 | link margin below which the primary is failing |
| `set pces.standby.advert <h>` | 0 (off) | advert silence after which the primary is failing |
| `set pces.standby.recover <min>` | 120 | healthy time before standing down, 10 to 1440 |
| `get pces.standby` | | `standby` or `active`, minutes in it and why; R_now / R_base, margin, last advert's age; floods relayed / missed by the primary, held here, changes (since boot or `clear stats`) |
| `get pces.standby.cfg` | | the settings |

Example `get pces.standby` reply (*illustrative*):

```
> standby 184m (healthy) primary=F7C3A1B2 ratio=0.75/0.81 margin=+9.5dB advert=1.2h relayed=2036 missed=899 held=2011 changes=3
```

The settings are saved in `/pces_ls` (bytes 13 to 24; a shorter file reads as off). Floods are matched
by `calcPacketHash`; TRACE packets are left out of the ratio.

With `pces.standby` set, the standby's adverts carry marker bit `0x0020` (feature 1, PCES family
`0xC5xx`, `link-stats_protocol_spec.md`) while in `standby`, so Commsol and PCES can show it and can
leave it out of their flood-path statistics (a standby relays no floods, so it collects none). The
link-stats and load answers are unchanged.

## What it does not do

- **Coverage elsewhere.** A standby must hear the primary well and serve the same area. A repeater that
  covers ground the primary doesn't reach is coverage, not a standby: holding back its floods leaves a
  hole the relay ratio can't see (the primary's copies reach the standby, not the users only the standby
  reaches).
- **Short fades.** The signals need several floods or minutes. A primary that misses one flood still
  misses it. (A per-flood variant, below, would cover that.)
- **Spoofed relays.** Path hashes aren't signed. Someone transmitting copies with the primary's hash as
  sender could keep the standby quiet while the primary is down. Only the advert signal resists that;
  set it where this matters.

## Open questions

1. **Path-hash collisions.** With 1-byte path hashes another repeater can have the primary's hash, and
   its copies count as the primary's. Count a copy only when its SNR fits the primary's link stats (within
   3 sd of the mean)? Or require 2-byte hashes from the packets counted, where the mesh uses them?
2. **Per-flood mode** (`pces.standby.floods hold`): hold each flood for the window and relay it only if the
   primary's copy didn't come. It covers single misses too and needs no thresholds, but adds the window's
   delay to every flood the standby relays, and it only works while the standby hears the primary, which a
   failing primary may stop being. Worth building as a third value, after the state machine has run?
3. **Primary under load.** At a high reserve the primary drops unscoped floods under load, which lowers the
   relay ratio exactly when the channel is busiest, and a standby taking over then adds load. Count only
   scoped floods in the ratio while the channel load (load stats) is above the primary's likely reserve?
4. **More than one primary.** One standby backing two primaries (a standby for a pair of hubs)?

## Validation before a release

- Host tests (`test/pces/test_standby.cpp`, done): start and stand down, unscoped-only, primary silent
  (takes over after 13 misses at a 0.8 baseline, then the random delay), a quiet night, a weak primary's
  baseline, a primary never heard, flapping, margin (sustained, brief, unknown), adverts (replayed, silent),
  copies and 1- / 2-byte hash collisions, a full table, settings, millis() wrapping.
- Replay (`tools/standby/`, built; to be run on tank's packet database): with one real repeater taken as the
  primary and a virtual standby at tank, how often it would have changed state, and why. On a synthetic day
  (a flood every 30 s, the primary relaying 80 %, dead from 8 h to 11 h) it stood down at 2.2 h, took over
  3.6 min after the primary died and stood down 2.1 h after it came back. A recording made by a repeater
  that transmits misses copies sent while it transmits; tank is in monitor mode and hears them all.
- On air, with the owner's go-ahead: a standby beside a primary, then the primary unplugged, its antenna
  removed, and plugged back in, checking each change of state and its time.
