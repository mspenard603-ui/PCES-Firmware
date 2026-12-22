# Airtime reserve for region-scoped floods (`pces.reserve`)

Airtime Reserve for scoped traffic (regions) decides which floods a repeater stops repeating when its
channel gets busy in order to preserve this allocation. It has a secondary feature called `fairness` 
that drops heavy flooders first rather than treating every flood source equally. The fairness feature
uses "sources" rather than identities. It groups floods by sender hash plus first relay, or by key 
where there is one, and acts by load only: a busy group gives way first under congestion, and no hash
is ever blocked outright.

New to this? [airtime-reserve_using.md](airtime-reserve_using.md) walks through it step by step.

## What it does

MeshCore floods can carry a region code (a *scoped* flood, sent on a region such as `#nh`) or none
(*unscoped*: every node that hasn't set a region sends this way, and so do older firmwares). When the
channel gets busy, every flood competes for the same airtime. With `set pces.reserve <percent>`, a
repeater keeps that share of its airtime for scoped floods: under load it stops repeating unscoped
floods first, so traffic between nodes that set a region keeps getting through. And among the
unscoped floods, the busiest senders give way first.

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
| `1min_load_tx` | its own transmit airtime | its duty cycle's share of the window: 60 s / (1 + `af`) — 30 s at the default `af 1`, 6 s at `af 9` (10 %) |
| `1min_load_ch` | its own transmit airtime plus the airtime of the packets it decoded | the whole window, 60 s |

For each figure, **the hard limit** is where only the reserve is left free: `allowance × (100 − percent) / 100`.
An unscoped flood goes through three stages as the figures rise (`used` includes this packet):

| stage | when, for either figure | unscoped floods |
|---|---|---|
| free | `used` ≤ half the hard limit | all repeated |
| heavy sources first | half the hard limit < `used` ≤ the hard limit | dropped if their **source is over its soft limit** (below); others repeated |
| full | `used` > the hard limit | all dropped |

So `set pces.reserve 80` (hard limit at 20 %) repeats every unscoped flood while own TX stays under 10 % of
its allowance and the channel under 10 % busy; between 10 and 20 % it holds back only the heaviest
unscoped senders; beyond 20 % it drops every unscoped flood. `100` drops every unscoped flood.

The full stage is exactly the 1.1.1 behaviour; the heavy-sources-first stage is new, and only ever
drops floods that 1.1.1 would have repeated from a source sending far more than the others. It is on
by default; `set pces.reserve.fair off` turns it off, and the reserve then behaves exactly as in 1.1.1.

**Choosing a value.** The figures need fairly high values to engage on a typical LoRa mesh:

| percent | heavy sources held back from | every unscoped flood stops at (own TX at `af 1` / channel) |
|---|---|---|
| 50 | 25 % | 15 s of TX a minute / 30 s busy (50 %) |
| 70 | 15 % | 9 s / 18 s (30 %) |
| 80 | 10 % | 6 s / 12 s (20 %) |
| 90 | 5 % | 3 s / 6 s (10 %) |

A LoRa channel shared by unsynchronised nodes loses much of its traffic to collisions well before it is
half busy, so the channel line is usually the one that matters at `af 1`; the own-TX line matters at a
low duty cycle. Start around 70 to 80, watch `get pces.reserve.load` and `get pces.reserve.stats` for a few hours, and adjust.

The `1min_load_ch` figure counts only packets this node decoded: collisions, packets too weak to decode
and other users of the band don't count, so the channel is busier than it says. (The channel-busy share
in `load`, from RSSI samples, sees more of that; it is not used here because it is not sampled with
`powersaving on`.)

## Heavy sources first

### Sources

The repeater groups unscoped floods by what each packet shows about its sender in the clear (most of a
packet is encrypted):

| packet | source | text in `pces.reserve.top` |
|---|---|---|
| advert | the first 4 bytes of the sender's public key | `Key:1F2E3D4C` |
| anonymous request (logins, link stats, load) | the first 4 bytes of the sender's public key | `Key:...` |
| DM, request, response, PATH | the 1-byte source hash, with the first relay's hash | `Sndr:7C>F7` (sender 7C, first relay F7) |
| channel message or datagram | the 1-byte channel hash, with the first relay's hash | `Chan:11>44` |
| anything else (ACK, TRACE, multipart, control, raw) | the payload type, with the first relay's hash | `Type:03>F7` |

A flood heard straight from its sender has no relay yet, and is shown without `>`.

A one-byte hash is shared by one node in 256; a stationary node nearly always enters the mesh through
the same relay, so two senders only share a source if they have the same hash *and* the same first
relay. If they do, they share one soft limit. Channel messages carry no sender in the clear, so
everyone on one channel behind one first relay is one source. A repeater can't verify a one-byte hash,
so this deals with broken and chatty nodes, not a deliberate attacker. (Adverts are signed, so their
key prefix is the sender's.)

### Soft limit (fair share per source)

For up to 32 sources the repeater keeps, over the same window, the airtime of the unscoped floods each
asked it to forward (**demand**, dropped ones included) and what it **forwarded**. A source is over its
**soft limit** (its fair share) when forwarding this flood would take it past:

```
soft limit = max(2 × average demand of the OTHER active sources, 1500 ms)   (alone: no limit)
```

The soft limit is measured against the others, so a source's own flooding never raises its own soft limit.

**Example**, every flood 250 ms, in the heavy-sources-first stage:

| source | floods in the last minute | the other four average | × 2 = soft limit | result |
|---|---|---|---|---|
| A | 40 | (6 + 4 + 2 + 8) / 4 = 5 | **10** | 10 of 40 repeated |
| B | 6 | (40 + 4 + 2 + 8) / 4 = 13.5 | 27 | all repeated |
| C | 4 | 14 | 28 | all repeated |
| D | 2 | 14.5 | 29 | all repeated |
| E | 8 | 13 | 26 | all repeated |

The 1500 ms floor (about 6 short floods a minute) keeps a busy source from being cut to almost nothing
when the others are nearly silent. When the table is full, a new source replaces the one with the least
demand in the window, never the busiest; sources past 32 aren't in the averages, which only makes the
soft limits more lenient.

## Commands

| command | |
|---|---|
| `get pces.reserve` | `> 0` (the percent) |
| `set pces.reserve <0-100>` | saved in `/pces_ls` (5th byte; a shorter file from an older build reads as 0) |
| `get pces.reserve.fair` / `set pces.reserve.fair on\|off` | the heavy-sources-first stage. Default **on**; it only acts while `pces.reserve` is above 0. Saved in `/pces_ls` (6th byte; a shorter file reads as on) |
| `get pces.reserve.stats` | `> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=1043 airtime_saved=223750ms` |
| `get pces.reserve.load` | `> 1min_load_tx=1180/30000ms 1min_load_ch=9400/60000ms` |
| `get pces.reserve.top` | `> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms` |

The stats count since the last restart or `clear stats` (RAM only: writing per packet to flash would wear it):

- `pass_scoped` / `pass_unscoped`: floods passed by this check (a passed flood can still be held back
  later, for example by the duty-cycle budget, so this is the decision, not a confirmed transmission)
- `drop_heavy`: unscoped floods dropped in the heavy-sources-first stage
- `drop_tx` / `drop_ch`: unscoped floods dropped past the hard limit, by which figure
- `airtime_saved`: the estimated airtime of all the dropped floods

`load` gives the two figures over the last minute, against their allowances. They are separate from the
stats because one remote CLI reply holds at most 159 characters. Far below the hard limit, the reserve doesn't
engage whatever its value.

`top` lists the three busiest unscoped sources in the window as **demand / forwarded / soft limit** in ms (`-`
when a source is alone and has no limit). Sources are counted even with the reserve at 0, so you can see
who is busy before choosing a value; the soft limit only applies in the heavy-sources-first stage.

## Acknowledgements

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
- **Heavy sources first**, before every unscoped flood is dropped.
- **Names:** `pces.reserve`, `pces.reserve.fair`, `.stats`, `.load` and `.top`, next to the other PCES
  settings.

## Not yet known

- Behaviour on air under real load: the lines above are arithmetic, not measurements.
- Whether one percentage for both figures is the right control, or each needs its own.
- Whether half the hard limit, twice the others' average and a 1.5 s floor are the right constants
  (`RESERVE_FAIR_FROM_PCT` in `AirtimeReserve.h`; `FAIR_HEADROOM`, `FAIR_FLOOR_MS` in `SourceFairness.h`).
