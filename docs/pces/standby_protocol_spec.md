# Standby repeaters: a backup that relays floods only when its primary fails

Status: built 2026-12-28 in PCES-Firmware (`src/helpers/StandbyWatch.{h,cpp}`, hooks in
`examples/simple_repeater/MyMesh.cpp`, host test `test/pces/test_standby.cpp`, replay tool `tools/standby/`),
not yet replayed on recorded traffic, on a device or in a release. Off by default. Written so it could go to
MeshCore upstream unchanged, since nothing in it depends on PCES. Figures marked *example* are starting points
to tune on real traffic, not measurements.

For operators: [`standby_using.md`](standby_using.md) (choosing a site, turning it on, checking it, tuning).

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
(`calcPacketHash`, which leaves the path out) with the primary's path hash (at the packet's width) in its
path: as the copy's sender, or earlier (the primary relayed it before the copy heard here). Each flood is
then counted as *relayed* or *missed*; later copies of a settled flood are not counted again.

A primary never relays every flood the standby hears: it may not hear some of them, and its own hop
limits, loop detection, region policy and reserve drop others. So the ratio is compared with the
primary's own **baseline**, learned while it is healthy:

```
R_base  = relayed / heard, exponentially aged, half-life 48 h; learned in `standby`, and while active
          from the start until the first failure (frozen after a failure, so a failed primary
          doesn't become the norm)
p_fail  = R_base x pces.standby.ratio (default 0.5): the rate of a primary taken as failed
failing = for m = N, 2N, 4N ... up to the 200 outcomes kept (N = pces.standby.floods_n, default 20):
          P(at most k relayed of m | rate p_fail) < 1e-4, k the relayed among the last m
```

That is: the standby takes over when the primary relays so few that even a primary relaying at **half**
its baseline would do that badly less than once in 10,000 tries. Two choices here came from replays
(Validation, below):

- **Tested against half the baseline, not the baseline.** Over 100 or more floods, a primary relaying at
  2/3 of its baseline (the mix of senders a standby hears changes through the day) is already
  "significantly" below it. A first version tested against the baseline itself and took over every day
  at a low baseline.
- **A small chance, 1e-4.** The test runs after every flood, about 50,000 times a week at a busy station.
  A fixed rule (R_now under 0.5 x R_base over 20 floods, as first proposed) is in effect a much larger
  chance: replayed, it took over about six times a week with nothing wrong.

Looking back over more floods (2N, 4N ...) lets a low baseline still be judged: at a baseline of 0.3, no
relay in 20 floods happens by chance 4 % of the time at p_fail = 0.15, but none in 80 only 2 in a million.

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
and timestamp, as every advert is. An advert counts only when:

- it comes from the primary's **pinned full key**. `set pces.standby` takes 4 bytes of the key (8 hex
  digits), which someone could grind a key to match; the first advert counted pins the sender's full
  32-byte key, saved in `/pces_ls`, and only that key counts after it. All 64 hex digits pin it at once.
  `get pces.standby.key` shows it;
- it was **heard directly** (path length 0). A relayed copy proves the primary exists somewhere, not
  that it is on air here, and may come through a bridge;
- its timestamp is **newer** than the last one counted. The first after a start (nothing to compare
  with) must be no older by the standby's clock than `pces.standby.advert` hours (24 h when that is 0),
  when the clock is set (2025 or later): a replayed old advert doesn't count.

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
- The baseline, the last 200 outcomes (a bit ring, 25 bytes), the counters: under 100 bytes.
- No flash writes per packet. The settings are in the PCES preference file; the state isn't saved (a
  reboot starts active, by design).

## Settings and CLI

The `get` commands are answered to a guest login too, with the same replies; `set` commands need admin (`src/helpers/PcesGuestCli.h`).

| Command | Default | |
|---|---|---|
| `set pces.standby <key prefix>` / `off` | off | the primary, by 4 or more bytes of its public key (8 hex digits or more); 32 bytes (64 hex digits) pin the full key at once |
| `get pces.standby.key` | | the pinned full key, or the prefix and "not pinned yet" |
| `set pces.standby.floods all` / `unscoped` | all | what standby holds back |
| `set pces.standby.window <s>` | 4 | how long a flood waits for the primary's copy, 1 to 15 s |
| `set pces.standby.ratio <0.1 .. 0.9>` | 0.5 | the share of the baseline a failed primary is taken to relay at (p_fail). Higher catches a partly failed primary sooner, but needs a steady baseline: 0.7 was safe from a baseline of 0.5 in the replays, not at 0.3 |
| `set pces.standby.floods_n <n>` | 20 | the fewest floods the ratio is judged over (then 2N, 4N ... up to 200), 10 to 100 |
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
  set it where this matters. Its own limits: the key is pinned on first use unless given in full (an
  impostor heard first gets pinned: check `get pces.standby.key`), and a fresh advert can still be
  relayed by hand onto the air within seconds (a live relay attack), which nothing short of a
  challenge to the primary would catch.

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
4. **A partly failed primary.** One relaying a third of its usual share (a deaf receiver) is caught slowly at
   the default ratio 0.5 (median 33 min to 3 h, by baseline, some missed at low baselines). The margin signal
   catches a fading link sooner where link stats are on; is a per-site `ratio` advice enough, or should the
   standby also watch the primary's relays per sender?
5. **More than one primary.** One standby backing two primaries (a standby for a pair of hubs)?

## Validation before a release

- **Host tests** (`test/pces/test_standby.cpp`, done): start and stand down; unscoped only; primary silent
  (at a 0.8 baseline: 20 misses, then the random delay); a quiet night; a weak primary's baseline; a week at
  a drifting 0.3 baseline (0.2 to 0.4 through the day) without a takeover, then its failure caught within
  20 min; a primary never heard; flapping; margin (sustained, brief, unknown); adverts (replayed, silent, relayed, an impostor's with the same prefix, stale after a start);
  copies and 1- / 2-byte hash collisions; a full table; settings; millis() wrapping; the binomial tail.
- **Replay of a real week** (`tools/standby/`: 53,954 flood copies tank recorded, 21 to 28 Dec 2026, with
  NH-MANCH as the primary). Tank is no standby site for NH-MANCH (since 23 Dec 99 % of the floods tank
  hears come through it, and with it gone tank hears almost nothing), so this shows stability more than
  detection. The first rule (fixed ratio over 20 floods) took over twice with nothing wrong while the
  baseline was about 0.3; the rule above stood by all week (98.8 % of the time, held back 98.6 % of floods),
  and caught a simulated 6 h outage in 2.9 h (26 floods heard in those 6 h). The recording keeps about one
  copy per flood (openhop stores few duplicates), where the firmware sees every copy.
- **Monte Carlo on real timing** (`tools/standby/montecarlo.py`): tank's 53,000 flood times (day and night
  density as recorded), a co-sited standby hearing each first from its sender, the primary relaying each
  with probability p0 + 0.1 sin(day) (the mix drifting through the day), and a 6 h outage on day 3 to 6,
  either dead (relays nothing) or deaf (relays p0 / 3). 30 simulated weeks per row, defaults:

  | Baseline p0 | False takeovers | Dead: caught after (median / max) | Deaf: caught after (median / max), missed |
  |---|---|---|---|
  | 0.3 | 0 | 16.5 / 26.5 min | 182 / 340 min, 16 of 30 missed |
  | 0.5 | 0 | 8.9 / 13.7 min | 73 / 333 min, 2 of 30 missed |
  | 0.8 | 0 | 5.0 / 8.4 min | 33 / 197 min |

  The first rule gave 54 to 121 false takeovers in 10 weeks per row (and so missed most outages, being
  active already); testing against the baseline instead of half of it, 54 at p0 0.3. A chance of 1e-6
  instead of 1e-4 gave no fewer false takeovers and caught a dead primary about half as fast. With a drift
  of +-0.15 (dips to half the baseline at p0 0.3), 2 false takeovers in 30 weeks at p0 0.3, none above.
  `ratio 0.7`: deaf caught in 10 to 39 min (median), none missed, no false takeovers from p0 0.5, but
  17 to 18 in 30 weeks at p0 0.3.
  Every standing down came 2.0 to 2.4 h after the primary returned (`recover` 120 min).
- **On air**, with the owner's go-ahead: a standby beside a primary, then the primary unplugged, its antenna
  removed, and plugged back in, checking each change of state and its time.
