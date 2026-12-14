# Airtime Reserve for Regions

## Overview
This is a user guide for `pces.reserve`, the PCES setting that reserves airtime for scoped traffic (regions)
and decides which floods a repeater stops repeating when its channel gets busy in order to preserve this
allocation. The setting is off by default. Turning it on sends nothing on air: it only changes which floods 
this repeater passes on.

The full specification is found here: [region_reserve.md](region_reserve.md);

## 1. What a repeater does with a flood

A *flood* is a packet meant to spread across the mesh: an advert, a channel message, a message to a
node whose route isn't known yet. Each repeater that hears a new flood repeats it once, so it spreads
hop by hop.

Every repeat costs **airtime**: the time the repeater's radio is transmitting. A short flood at the
common US settings (SF7, 62.5 kHz) takes about a quarter of a second. Only one radio in range can
transmit at a time without the packets colliding, so airtime is the channel's limited resource.

MeshCore always allows a repeater to *not* repeat a flood. Other repeaters may still pass it on, so
dropping a flood here doesn't stop it everywhere; it stops this repeater spending airtime on it.

## 2. Evaluate: How busy is the channel? Read the load

Before changing anything, evaluate what your local airtime looks like. This can be done with this CLI command:

```
get pces.reserve.load
```

A typical answer:

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Both figures cover the **last minute**:

- `1min_load_tx=4200/30000ms`: this repeater transmitted for 4.2 s in the last minute. Its allowance is 30 s
  (with MeshCore's default duty cycle of 50% a repeater may transmit up to half the time). So its
  own TX is at **14 %** of its allowance.
- `1min_load_ch=15600/60000ms`: its own TX plus the packets it received and decoded came to 15.6 s of the last
  60 s. So the channel, as this repeater hears it, was busy **26 %** of the time.

The **load** is the larger of the two: here **26 %**. The rest of this guide works from it.

How busy is busy? LoRa nodes don't wait for each other in an orderly way, so packets start to collide
long before the channel is full. Around 20 to 30 % busy, a noticeable share of packets is already being
lost. Under 10 %, there is nothing to manage: leave the setting off.

(The `1min_load_ch` figure counts only packets this repeater could decode. Collisions and packets too
weak to decode don't count, so the real channel is a little busier than it says.)

## 3. Regions: giving floods a scope

MeshCore floods can carry a **region code**, such as `#us-nh`, set by the end user's app and companion device.
A flood with one is *scoped*; a flood without one is *unscoped*. Nodes that haven't set a region, and older
firmware, send unscoped floods. And, while a repeater can be configured for a region code, default MeshCore
repeater firmware forwards all floods even so. This makes regions opt-in by end users. And flood traffic seldom
goes down even if implemented across many repeaters.

This is the limitation Airtime Reserve steps in to fill. A repeater can always tell the two apart. And, while this
firmware obeys the standing MeshCore order of flooding unscoped traffic. It will now do so only up to point 
you specify.

## 4. Airtime Reserve: the setting and its hard limit

**The idea:** when the channel gets busy, stop repeating unscoped floods, so scoped traffic keeps
getting through.

**The setting** is the share of airtime to *keep free* for scoped floods, in percent:

```
set pces.reserve 80
```

means "keep 80 % free". The load at which only that 80 % is left free, 20 %, is **the line**. Past the
hard limit, every unscoped flood is dropped. Scoped floods are never dropped.

| `pces.reserve` | the hard limit |
|---|---|
| 0 | off |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: no unscoped flood is ever repeated |

## 5. Fairness: the busiest senders go first

Dropping every unscoped flood at once is blunt: often the channel is busy because of one node sending
far too many floods (a node advertising every few minutes, an app stuck retrying, a bot). So before
the hard limit, the reserve first drops just those heavy flooders.

From **half the hard limit** (10 % load at `pces.reserve 80`), an unscoped flood is dropped if its **source**
has already been repeated more than its **fair share** in the last minute. Everyone else's unscoped
floods are still repeated, until the hard limit.

This stage is on by default. To have only the hard limit (every unscoped flood dropped past it, nothing
before), turn it off:

```
set pces.reserve.fair off
```

With it on there is a soft limit on a per source basis as well as the hard limit. So, as the load rises, three stages:

| Load (at `pces.reserve 80`) | Throttling | Unscoped floods |
|---|---|---|
| under 10 % | none | all repeated |
| 10 to 20 % | heavy sources first | the busiest senders held back; the rest repeated |
| over 20 % | full | all dropped |

### What a "source" is

The repeater can't read most packets (they're encrypted), so it groups floods by what each packet shows:
the sender's key for adverts, otherwise a short 1-byte sender or channel hash plus the first repeater the flood
passed through. Each group is a **source**. You'll see them in `get pces.reserve.top` as, for example,
`Key:1F2E3D4C` (an advert key) or `Sndr:7C>F7` (sender 7C, first relayed by F7).

### What a fair share is

Each source's limit is **twice what the other sources average** over the last minute.

Step by step, with every flood taking 250 ms. In the last minute the repeater was asked to repeat
unscoped floods from five sources:

| Source | Floods in the last minute |
|---|---|
| A (a node stuck re-advertising) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Take A. The *other* four sent 6, 4, 2 and 8: an average of 5. Twice that is **10**. So A gets 10 of its
40 floods repeated, and 30 are dropped.

Take E. The others sent 40, 6, 4 and 2: an average of 13. Twice that is 26. E sent 8, well under: all
repeated. B, C and D are under theirs too.

| Source | The other four | Their average | × 2 = soft limit | Result |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 of 40 repeated |
| B | 40, 4, 2, 8 | 13.5 | 27 | all 6 repeated |
| C | 40, 6, 2, 8 | 14 | 28 | all 4 repeated |
| D | 40, 6, 4, 8 | 14.5 | 29 | all 2 repeated |
| E | 40, 6, 4, 2 | 13 | 26 | all 8 repeated |

Two things to notice:

- **Only A is held back.** A's flooding raises the others' averages, so ordinary nodes are nowhere near
  their soft limits.
- **A can't raise its own limit by sending more**, because its own floods aren't in its average.

Two safety rules:

- **A minimum.** Every source may always use 1.5 s of airtime a minute, about 6 short floods. If the
  others were nearly silent (1 flood each), twice their average would be just 2 floods; A still gets 6.
- **Alone, no soft limit.** A source with no others to compare with is never held back. Until the hard limit is hit.

The soft limits are counted in airtime rather than floods, because a long packet costs several times a short
one. And the minute slides: A's floods pass again as its older ones age out of the last 60 seconds.

## 6. An Example

You set `pces.reserve 80`. The hard limit is at 20 %, the heavy-sources-first stage soft limit starts at 10 %. Source A
is sending far more than everyone else; a quiet node Q sends now and then.

| Load | An unscoped flood from Q | An unscoped flood from A | Any scoped flood |
|---|---|---|---|
| 8 % | repeated | repeated (under 10 %: free) | repeated |
| 14 % | repeated | **dropped**: A is over its fair share | repeated |
| 26 % | **dropped**: past the line | **dropped**: past the line | repeated |

With the load from step 2 (26 %), the repeater is past the hard limit: it is repeating scoped floods only. As
the channel quietens below 20 %, Q's floods come back; below 10 %, A's come back too.

## 7. Monitoring

**Is a reserve threatened?** Sources are counted even with the reserve feature is disabled, so you can look before you set it:

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

The three busiest unscoped sources in the last minute, each as **demand / forwarded / soft-limit** in
milliseconds. Five sources were heard in the last minute (the other two asked for 1 s each), 15.5 s
in all. `Sndr:AA>F7` asked for 10 s; the other four asked for 5.5 s, an average of 1.375 s, so its soft limit is
twice that, 2.75 s. It was forwarded exactly 2.75 s: it is being held back. `Key:1F2E3D4C` and `Chan:11>44`
asked for far less than their soft limits (the others' averages include AA's 10 s), so they got everything
they asked for.

**What was dropped.** `get pces.reserve.stats` counts since the last restart:

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: floods it let through
- `drop_heavy=37`: unscoped floods dropped in the heavy-sources-first soft limit stage
- `drop_tx` / `drop_ch`: unscoped floods dropped past the hard limit, by which figure crossed it (`tx` own
  transmitting, `ch` the channel)
- `airtime_saved`: the airtime all of that saved this repeater

## 8. Scenarios and Guidance

- **Quiet channel (load mostly under 10 %):** leave it at 0.
- **Region codes in use, outside or unconfigured traffic crowding in:** `set pces.reserve 75` (heavy
  sources from 12.5 %, every unscoped flood past 25 %).
- **Nobody near you sets a region:** everything is unscoped, so past the hard limit this would drop every
  flood. Leave it off, or use a low value such as `50` (heavy sources from 25 %, all unscoped past 50 %)
  so mainly the heavy-sources soft limit stage acts.
- **You want only the hard line, as in PCES v1.1.1:** `set pces.reserve.fair off`.
- **Not sure:** watch `get pces.reserve.load` and `get pces.reserve.top` over a busy evening first.

To undo:

```
set pces.reserve 0
```

The setting takes effect at once and is kept across restarts. The counters (`pass_scoped`,
`drop_heavy`, `airtime_saved`...) start from zero after each restart.

## 9. What this can't do

- **Stop a flood mesh-wide.** Dropping a flood here only saves this repeater's airtime; other repeaters
  decide for themselves.
- **Stop a deliberate attacker.** The short hashes in most packets can't be checked, so a sender can
  change them. The heavy-sources stage handles broken and chatty nodes.
- **Hold back a chatty node's scoped floods.** Scoped floods are never dropped here.
- **See the whole channel.** The load counts what this repeater decodes. A noisy site, or collisions,
  make the real channel busier than the figures say.
- **Measured settings.** The numbers in this guide are arithmetic, not results from a busy mesh yet.
  Reports of what works are welcome.
