# Per-source fairness for floods (`pces.fair`)

Status: in the repeater firmware, not yet released. Built and host-tested; not yet run on air.

New to this? [airtime-using.md](airtime-using.md) walks through it, and `pces.reserve`, step by step.

## What it does

Every flood a repeater hears asks it for airtime. Usually there is enough for all of them, but one
chatty node (an advert every few minutes, an app stuck retrying, a bot) can take a large share of a
busy channel. With `set pces.fair <percent>`, a repeater watches which sources its floods come from,
and once the channel is loaded past that line it forwards each source at most **twice what the other
sources average** over the last minute. A quiet source is never held back; a source well above the
others is cut down to that limit while the load lasts.

- **Default 0:** off. Sources are still counted, so `get pces.fair.top` shows who is busy before you
  choose a value.
- **Floods only.** Direct packets (logins, replies along a route, traces, firmware updates over the
  mesh) go where their sender routed them and are never held back here, nor are this repeater's own
  packets.
- **Nothing is blocked outright.** A held-back source still gets its limit, and at least 1.5 s of
  airtime a minute whatever the others do; once the load drops below the line, everything passes again.
- **Local only:** nothing is sent and no other node has to run this firmware. Dropping a flood is
  always allowed in MeshCore.

## What a "source" is

A repeater can't decrypt most packets, so it can only go by what each packet shows in the clear:

| packet | source | text in `pces.fair.top` |
|---|---|---|
| advert | the first 4 bytes of the sender's public key | `K:1F2E3D4C` |
| anonymous request (logins, link stats, load) | the first 4 bytes of the sender's public key | `K:...` |
| DM, request, response, PATH | the 1-byte source hash, with the first relay's hash | `S:7C>F7` (sender 7C, first relay F7) |
| channel message or datagram | the 1-byte channel hash, with the first relay's hash | `C:11>44` |
| anything else (ACK, TRACE, multipart, control, raw) | the payload type, with the first relay's hash | `T:03>F7` |

A flood heard straight from its sender has no relay yet, and is shown without `>`.

**Why the first relay.** A one-byte hash is shared by one node in 256. A stationary node nearly always
enters the mesh through the same relay, so two different senders only share a source if they have the
same hash *and* the same first relay. If they do, they share one limit; that matters only while that
source is the busiest on a loaded channel.

**Channel messages** carry no sender in the clear, so everyone on one channel behind one first relay is
one source. That is one channel's traffic through one entry point, which is a sensible unit to be fair
between.

**Not a defence against a deliberate attacker:** a repeater can't verify a one-byte hash, so a sender
can change it with every packet. Fairness deals with broken and chatty nodes, not attacks. (Adverts are
signed, so their key prefix is the sender's.)

## How it decides

Over the last 50 to 60 seconds (the same six 10-second sliding slots as `pces.reserve`), the repeater
keeps for up to 32 sources:

- **demand:** the airtime of the floods from that source that reached this check (dropped ones too, so a
  held-back source can't reset itself by being held back);
- **forwarded:** of those, what this check let through.

The **load** is the larger of the two figures in `pces.reserve.stats`: own TX against the duty-cycle
allowance, and own TX plus decoded packets against the window. Then, for each flood:

```
if load < pces.fair:   pass
limit = max(2 × average demand of the OTHER active sources, 1500 ms)   (alone: no limit)
if forwarded + this packet's airtime > limit:   drop
else:   pass
```

The limit is measured against the others, so a source's own flooding never raises its own limit.

**Example.** Nine nodes each send one flood every 10 s (about 6 a minute, 250 ms each); one node sends
one a second. With the channel over the line, the busy node is limited to 2 × 1.5 s = 3 s a minute,
12 of its 60 floods; the nine others pass untouched.

**Table full.** 32 sources are tracked at once; a new source takes the place of the one with the least
demand in the window (an idle one first), never the busiest. Sources beyond 32 aren't counted in the
average, which only makes the limit more lenient.

**With the airtime reserve.** Both can be on. The reserve runs first and drops unscoped floods under
its own line; a flood it drops still counts as its source's demand. Fairness then applies to every
flood that is left, scoped or not.

**Choosing a value.** The load line uses the same percentages as `pces.reserve.stats` shows for `tx` and
`ch`. A channel at 20 to 30 % busy is already losing packets to collisions, so 20 to 30 is a reasonable
start. Watch `get pces.fair.top` for a while: the sources at the top, and whether their forwarded
figure stays below their demand, show what it does.

## Commands

| command | |
|---|---|
| `get pces.fair` | `> 0` (the load line in percent) |
| `set pces.fair <0-100>` | 0 = off. Saved in `/pces_ls` (6th byte; a shorter file from an older build reads as 0) |
| `get pces.fair.stats` | `> fair=25% load=31% sources=14 pass=812 drop=37 saved=9250ms` |
| `get pces.fair.top` | `> S:AA>F7 15000/3000/3000 K:1F2E3D4C 1500/1500/6250 C:11>44 1250/1250/6375` |

- `load`: the figure compared with the line, now.
- `sources`: sources with any demand in the window.
- `pass` / `drop` / `saved`: floods passed and dropped by this check since the restart (RAM only), and
  the estimated airtime of the dropped ones.
- `top`: the three busiest sources in the window as demand / forwarded / limit in ms (`-` when a source
  is alone and has no limit). The limit is shown even when the load is below the line; it only applies
  above it.

## Not yet known

- Behaviour on air under real load. The numbers above are arithmetic.
- Whether twice the others' average and a 1.5 s floor are the right constants (`FAIR_HEADROOM`,
  `FAIR_FLOOR_MS` in `src/helpers/SourceFairness.h`).
