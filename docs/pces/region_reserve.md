# Airtime reserve for region-scoped floods (`pces.reserve`)

Status: in the repeater firmware from PCES v1.1.1. Built and host-tested; not yet run on air.

New to this? [airtime-using.md](airtime-using.md) walks through it, and `pces.fair`, step by step.

## What it does

MeshCore floods can carry a region code (a *scoped* flood, sent on a region such as `#nh`) or none
(*unscoped*: every node that hasn't set a region sends this way, and so do older firmwares). When the
channel gets busy, every flood competes for the same airtime. With `set pces.reserve <percent>`, a
repeater keeps that share of its airtime for scoped floods: under load it stops repeating unscoped
floods first, so traffic between nodes that set a region keeps getting through.

- **Default 0:** nothing changes. A repeater only does this when its operator sets a value.
- **Never dropped here:** scoped floods (a region this repeater knows), direct packets (logins,
  replies along a route, traces, firmware updates over the mesh) and this repeater's own packets.
- **Local only:** nothing is sent and no other node has to run this firmware. Dropping a flood is
  always allowed in MeshCore, so mixed networks are safe.
- A flood with a region this repeater doesn't know is already not repeated by stock MeshCore; that
  is unchanged.

## How it decides

Over the last 50 to 60 seconds (six 10-second slots, sliding), the repeater adds up two figures from
counters it keeps anyway:

| figure | what | allowance |
|---|---|---|
| `tx` | its own transmit airtime | its duty cycle's share of the window: 60 s / (1 + `af`) — 30 s at the default `af 1`, 6 s at `af 9` (10 %) |
| `ch` | its own transmit airtime plus the airtime of the packets it decoded | the whole window, 60 s |

An unscoped flood is dropped when, for either figure, what is left of the allowance after this packet
would be less than the reserve (that percent of the allowance):

```
drop if  allowance - used  <  allowance × percent / 100  +  this packet's airtime
```

So `set pces.reserve 80` repeats unscoped floods while the node's own TX stays under 20 % of its
allowance and the channel (as this node hears it) under 20 % busy, and drops them beyond either line.
`100` drops every unscoped flood.

**Choosing a value.** The two figures need fairly high values to engage on a typical LoRa mesh:

| percent | own TX line at `af 1` (30 s allowance) | channel line |
|---|---|---|
| 50 | 15 s of TX a minute | 30 s busy a minute (50 %) |
| 70 | 9 s | 18 s (30 %) |
| 80 | 6 s | 12 s (20 %) |
| 90 | 3 s | 6 s (10 %) |

A LoRa channel shared by unsynchronised nodes loses much of its traffic to collisions well before it is
half busy, so the channel line is usually the one that matters at `af 1`; the own-TX line matters at a
low duty cycle. Start around 70 to 80, watch `get pces.reserve.stats` for a few hours, and adjust.

The `ch` figure counts only packets this node decoded: collisions, packets too weak to decode and
other users of the band don't count, so the channel is busier than `ch` says. (The channel-busy share
in `load`, from RSSI samples, sees more of that; it is not used here because it is not sampled with
`powersaving on`.)

## Commands

| command | |
|---|---|
| `get pces.reserve` | `> 0` (the percent) |
| `set pces.reserve <0-100>` | saved in `/pces_ls` (5th byte; a shorter file from an older build reads as 0) |
| `get pces.reserve.stats` | `> reserve=80% scoped=812 unscoped=95 drop_tx=0 drop_ch=1043 saved=214500ms tx=1180/30000ms ch=9400/60000ms` |

The stats count since the last restart (RAM only: writing per packet to flash would wear it):

- `scoped` / `unscoped`: floods passed by this check (a passed flood can still be held back later,
  for example by the duty-cycle budget, so this is the decision, not a confirmed transmission)
- `drop_tx` / `drop_ch`: unscoped floods dropped, by which line
- `saved`: the estimated airtime of the dropped floods
- `tx` / `ch`: the two figures now, over their allowances. Far below the line, the reserve doesn't engage
  whatever its value

## Where the idea comes from

ACETyr's MeshCore forward filter (`fwd.scoped.reserve`, [github.com/ACETyr/MeshCore](https://github.com/ACETyr/MeshCore),
`docs/forward-filter.md`). Kept from it: one percentage, default 0, unscoped floods only, scoped and
direct traffic untouched, the decision in `allowPacketForward` using the region MeshCore has already
resolved for the packet, a short window rather than the duty-cycle budget (their measurement: the hourly
budget sits nearly full on a busy mesh, so a percentage of it never trips), counters since boot, and a
stats command that shows the gate's inputs. The code is written new.

Different here:

- **The channel figure.** ACETyr's gate looks only at the node's own TX against its duty-cycle
  allowance. At MeshCore's default `af 1` (a 50 % duty cycle, usual where no duty-cycle rule applies,
  such as the US 915 MHz band) that allowance is 30 s a minute, which a repeater rarely uses, so the
  gate would rarely engage. The channel figure engages on a busy channel whatever the duty cycle.
- **A sliding window** of 10-second slots instead of a tumbling 60-second one, so a burst just after the
  window turns over still counts.
- **Names:** `pces.reserve` and `pces.reserve.stats`, next to the other PCES settings.

## Not yet known

- Behaviour on air under real load: the lines above are arithmetic, not measurements.
- Whether one percentage for both figures is the right control, or each needs its own.
