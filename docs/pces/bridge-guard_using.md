# Stopping Bridged Floods on a Repeater (Bridge Guard)

## Overview

An Internet bridge hears packets in one place and transmits them somewhere else. When it plays a
far-away mesh onto your air, the first repeater that hears those packets floods them into your mesh,
and every repeater after it does the same. On 2026-12-26 a bridge brought a Florida mesh into the New
Hampshire Seacoast this way: hundreds of floods a day, and nearby repeaters that stopped answering.

With the bridge guard on, a repeater stops relaying that traffic. It uses two rules:

1. **Far adverts.** A flood advert carries its origin's position and the number of hops it travelled.
   One that came farther than radio can carry it in that many hops is not relayed.
2. **Hops that carry far adverts.** The hops those adverts came through are learned. Once far adverts
   from two different nodes have come through a hop, and no local advert has, floods through that hop
   are not relayed for a day: chat, messages, requests, anything.

It sends nothing on air and never touches direct packets. It is **off by default**.

The full specification, with the data behind the limits: [`bridge-guard_protocol_spec.md`](bridge-guard_protocol_spec.md).

## 1. Before You Turn It On

**The repeater needs its own position.** Without one the guard can't measure distances and does nothing.
Check it with `get lat` and `get lon`; set it with `set lat <degrees>` and `set lon <degrees>`.
It doesn't have to be exact: the limits are hundreds of kilometres.

**Rule 2 needs paths with 2-byte hops (or wider).** A 1-byte hop is shared by hundreds of nodes, so the
guard never learns one. On a mesh where nodes use 1-byte path hashes only rule 1 works. That still
stops a bridge's adverts, so your nodes don't learn far-away contacts and start messaging them.

**What it costs:** about 3.8 KB of RAM and a little work per flood. Nothing is transmitted.

## 2. Turn It On

```
set pces.bridge on
OK
```

The setting is saved and survives a reboot. `set pces.bridge off` turns it off again.

## 3. Check It Is Working

```
get pces.bridge
> on reach=400 link=150 far_adverts=10 dropped=759 marked=6
```

(Illustrative figures.)

| Field | Meaning |
|---|---|
| `on` / `off` | the switch |
| `reach`, `link` | the distance limits in km (section 4) |
| `far_adverts` | adverts not relayed because they came from too far for their path (rule 1) |
| `dropped` | floods not relayed because their path had a marked hop (rule 2) |
| `marked` | hops marked now |

The counts are kept since the restart or `pces.bridge.clear`. A note at the end means the guard isn't
fully working:

- `(no position set: inactive)`: set the repeater's position (section 1).
- `(local table full: not marking)`: the repeater has heard more local hops in a day than it can
  remember, so it doesn't mark new ones (it could mark a local one by mistake). Marks already made stay.

On a quiet mesh with no bridge, every count stays at 0. That is normal.

**The marked hops:**

```
pces.bridge.list
> FBC9 o=2 d=412 3h
6B03 o=2 d=198 3h
```

(Illustrative.) Each line is a hop (the first 2 bytes of a relay's key), newest first: `o` far
origins seen through it, `d` floods dropped through it, then hours since the last far advert through it.
`> none marked` when there are none.

A mark lasts 24 hours after the last far advert through that hop. A local advert through it unmarks it at once.

## 4. Choosing reach and link

An advert is **far** when its origin is farther than `reach` + (links − 1) × `link` km, where links is
its hop count + 1. The defaults are `reach` 400 km and `link` 150 km: one long link of up to 400 km,
then 150 km for each further link.

These defaults were checked against four days of adverts heard near Manchester NH: no local advert was
far, and every bridged one was. Real single links there reach about 175 km. Local adverts average 11 km
per link.

Change them only if your mesh has longer links than that, for example mountain-top or airborne nodes:

```
set pces.bridge.reach 500
set pces.bridge.link 200
```

Each takes 1 to 5000 km and is saved. Higher limits stop fewer bridges; a bridge from a few
hundred kilometres away looks like a long radio path and can't be told apart this way.

## 5. Troubleshooting

**A local node's adverts aren't getting through.** Its advert may give a wrong position (a typo, or a
position copied from somewhere else). The guard then sees it as far and doesn't relay its adverts beyond
this repeater. Its other traffic still passes: rule 2 needs two different far origins, and a local node's
neighbours relay local adverts too. Fix the node's position.

**A hop you know is local is in `pces.bridge.list`.** That shouldn't happen, because any local advert
through it unmarks it. `pces.bridge.clear` forgets every mark at once. Please report it, with the
`pces.bridge.list` line, the time, and what that node is.

**Bridged floods still get through.** Learning waits for the bridge's adverts, which come every few
hours: in the Florida case the first marks came 7 hours after the first bridged flood. A bridge that
passes no adverts, or rewrites paths, isn't caught.

**The counts reset.** The marks and counts are kept in RAM: a reboot forgets them, and the guard learns
again from the next adverts. The settings themselves are saved.

## CLI

| Command | |
|---|---|
| `get pces.bridge` | the switch, the limits, the counts and the number of marked hops |
| `set pces.bridge on\|off` | the bridge guard on or off. Default **off** |
| `set pces.bridge.reach <km>` | the one long link allowed (default 400) |
| `set pces.bridge.link <km>` | each further link (default 150) |
| `pces.bridge.list` | the marked hops, newest first |
| `pces.bridge.clear` | forget every marked hop and the counts |
