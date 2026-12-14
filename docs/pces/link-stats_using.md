# Link Statistics: Using the `linkstats` Command

## Overview

A repeater running PCES firmware measures how well it hears each neighboring repeater, from the packets
it receives anyway: every relayed flood names the repeater that sent the copy, and the radio reports the
signal it came in with. It keeps a running average and spread of the SNR per neighbor, with older
measurements fading away. The admin CLI command `linkstats` shows that table. Measuring sends nothing on
air.

A PCES server reads the same table over the mesh to find the best paths. This page is the operator's
side: turning it on, reading the table, and what the numbers tell you. The data format a PCES server
reads is in [`link-stats_protocol_spec.md`](link-stats_protocol_spec.md).

## 1. Check It Is On

Link statistics are **on by default**.

```
get pces.linkstats
> on
```

To turn it off (no measuring, no answers to PCES servers, its advert marker bit cleared from the next
advert): `set pces.linkstats off`.

## 2. Read the Table

Log in as admin (remotely or over USB) and send `linkstats`. An example (the numbers here are
illustrative):

```
6 links: key SNR/sd dB, w=weight, age
F7C3 +9.5/1.2 w41 3m
44FC +4.0/2.1 w17 12m
6E? -3.5/1.8 w6 1h
A855 +1.0/3.4 w2 9h
more: linkstats 4
```

The first line says how many neighbors are in the table and what the columns are. Each line after it is
one neighbor, most measured first:

| Field | Example | Meaning |
|---|---|---|
| key | `F7C3` | the neighbor: the first 2 bytes of its public key |
| key? | `6E?` | a neighbor known so far only by the hash in packet paths (see 4) |
| SNR | `+9.5` | the average SNR its packets arrive with here, in dB |
| sd | `1.2` | the spread of that SNR (standard deviation), in dB |
| w | `w41` | the weight: about how many recent packets the average rests on |
| age | `3m` | time since the last packet from it (`m` minutes, `h` hours, `d` days) |

A remote reply holds about 4 neighbors. When more are left, the last line gives the command for the
next ones: `linkstats 4` lists from the fifth on.

So the first line says: this repeater hears F7C3 at +9.5 dB on average, steadily (spread 1.2 dB), from
about 41 recent packets, the last one 3 minutes ago.

## 3. What the Numbers Tell You

**SNR against the decode limit.** What matters is how far the SNR is above the lowest SNR the radio can
still decode at your spreading factor:

| SF | Decodes down to |
|---|---|
| 5 | −2.5 dB |
| 6 | −5 dB |
| 7 | −7.5 dB |
| 8 | −10 dB |
| 9 | −12.5 dB |
| 10 | −15 dB |
| 11 | −17.5 dB |
| 12 | −20 dB |

(SX1262 figures. SF5 and SF6 need an SX126x or LR11xx radio: the older SX127x has no SF5, and SF6 only
without a packet header, which MeshCore doesn't use.)

At SF7, F7C3 at +9.5 dB has 17 dB to spare; 6E at −3.5 dB has 4 dB, so a small fade loses packets.

**The spread.** A small sd means a steady link. A large one means the signal swings (fading,
obstructions, a moving node), and the average alone overstates how often it gets through. Average minus
spread is a fairer figure for the weak moments: A855 at +1.0 ± 3.4 dB often drops to about −2.4 dB.

**The weight.** Each packet adds 1, and the whole weight halves every 48 hours. A high weight means many
recent packets; a weight of 1 or 2 is one or two packets, too few to trust the average or the spread.

**The age.** How long since it last heard that neighbor. A neighbor not heard for days fades in weight
and eventually gives its place to a new one.

**One direction only.** The table measures the neighbor → this repeater direction. The other direction
is in the neighbor's own table, if it runs PCES firmware too; a PCES server combines the two.

## 4. Which Neighbors Appear

- **Repeaters and room servers only.** Companions and sensors are never listed: there is no public list
  of the phones a repeater hears.
- A neighbor is measured from **relayed floods** (the copy it sent on), from its **own adverts heard
  directly** (SNR only), and from **TRACE** packets passing through.
- **`key?` entries.** A packet path names a repeater only by a short hash (1 to 3 bytes). The repeater
  can turn that into the neighbor's key once it has heard the neighbor's own advert directly and no other
  neighbor shares the hash. Until then the entry shows the hash with `?`.
- **The same neighbor twice.** One neighbor can be heard under a 1-, 2- or 3-byte hash, as each sender
  chooses. Entries that clearly belong together are merged; a short hash that two neighbors share stays
  separate.
- **32 neighbors at most.** When the table is full, a new neighbor replaces the one with the lowest
  weight.

## 5. More Detail over USB

Typed at the USB serial console, `linkstats` lists every neighbor, with its RSSI and sample count. For
example (illustrative numbers):

```
link stats: 6 of 32, half-life 48h
F7C3    snr +9.5 sd 1.2 w 41 rssi -98 n 212 age 3m
44FC    snr +4.0 sd 2.1 w 17 rssi -109 n 64 age 12m
CF01    snr +6.0 sd 0.0 w 1 rssi 0 n 1 age 2h advert
```

| Field | Meaning |
|---|---|
| `6 of 32` | neighbors in the table, of the most it keeps |
| `half-life 48h` | how fast old packets fade: their weight halves every 48 hours |
| `rssi` | the average signal level, in dBm (0: none yet; adverts carry no RSSI here) |
| `n` | packets ever counted from it (the weight fades, this doesn't) |
| `advert` | measured from its adverts only so far |

## 6. Troubleshooting

| You see | What it means / what to do |
|---|---|
| `linkstats off (set pces.linkstats on)` | link statistics are off: `set pces.linkstats on` |
| `0 links` | just restarted, or the table was just cleared: neighbors appear as their packets are heard (relayed floods, their adverts) |
| a neighbor stays `key?` | its own advert hasn't been heard directly since the restart, or another neighbor shares its hash |
| every weight dropped at once | the clock was set (or jumped) forward after samples were taken, which ages the whole table. Set the clock first, or `linkstats clear` after |
| a neighbor you expect is missing | it isn't heard directly, or it isn't a repeater or room server, or the table is full of neighbors heard more often |

The table is kept in RAM only: a restart empties it. To start it again by hand: `linkstats clear`.

## CLI

| Command | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | link statistics on or off. Default **on** |
| `linkstats [N]` | the table, most measured first, from entry N (more detail over USB) |
| `linkstats clear` | empty the table |
