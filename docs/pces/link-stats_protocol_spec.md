# PCES Link Statistics: Protocol Specification

Using the packets it receives, a repeater running this firmware measures how well it hears each
neighboring repeater and stores these stats in a table. It can then answer a small anonymous
request with the table. This provides important link quality information. It sends nothing on
its own.

This firmware is based on MeshCore v1.18.0 simple_repeater; 'stock' here is in reference to this.
The added PCES request type `0x1C` is provisional until MeshCore allocates one.

## Why

PCES (Path Computation Element Service, named after RFC 4655) answers "What is the best path from
A to B?" from measured link quality. A PCES server can measure links only near its own station: its
own traces, what it hears, the neighbor tables it can reach. Whereas a repeater hears its own links all
the time. Every flood packet it receives names the hop that just sent it (the last hash in the
path), so it can measure **neighbor → itself** on every packet without transmitting. With the
firmware on both ends, a link is measured both ways.

This provides three important aspects to a mesh as a public good: 
1. It provides mesh ops with numeric scores on how well various repeaters are doing
2. Reduces flood packets
3. Improves transmission and Ack success rates for clients

## Samples

Taken in `logRx()`, which `Dispatcher::checkRecv()` calls for every packet parsed (duplicates
included, before routing), with `snr = pkt->getSNR()` and `rssi = _radio->getLastRSSI()`.
`hops` is the number of hashes already in a flood's path (`getPathHashCount()`, bits 0-5 of the
path-length byte): each repeater that relays a flood appends its hash, so `path[hops-1]` is the
repeater that sent the copy just heard. A flood arriving with path `6E 8B F7` has hops = 3, sent by
F7. A TRACE's path field holds SNR bytes instead (`snrs` of them, one for each hop completed so far).

The following table outlines where, and where not, link data comes from:
| PACKET | SENDER | SAMPLED? |
|---|---|---|
| flood with hops ≥ 1, not TRACE | `path[hops-1]`, width `getPathHashSize()` | yes |
| ADVERT with path count 0, repeater or room server | the advert's public key | yes (SNR only) |
| ADVERT with path count 0, any other type (companion, sensor) | | **no**: no public list of the phones a repeater hears |
| other flood, path count 0 | the originator, not named | no |
| TRACE (direct) with snrs ≥ 1 SNR bytes in its path | route hop snrs-1 (width `1 << (flags & 3)`) | yes |
| other direct packets | not in the packet (the path holds the hops still ahead) | no |

Sample Filtering: a copy is sampled when its sender is named in the packet, is a relay (repeater 
or room server), and isn't this repeater itself. The only copies naming a sender that isn't a relay
are zero-hop adverts from companions and sensors, which are left out for privacy.

## Keys

A sample is stored against the neighbor's **public key prefix** (4 bytes) when its hash matches
exactly one entry of the legacy neighbor table (filled from zero-hop repeater adverts). Otherwise it
is stored against the **hash as heard** (1 to 3 bytes) and flagged unresolved. The upstream PCES server
may opt to make the hash unambiguous using its location.

One neighbor can be heard under several keys: its 1-, 2- or 3-byte path hash (each packet's
originator chooses the width) and, once resolved, its key prefix. A key that extends another
(`F7C3` extends `F7`, `F7C3A1B2` extends `F7C3`) is taken as the same neighbor when nothing else in
the table extends the shorter one: the entry is widened, keeping its history, or the shorter entry
is pooled into the longer one. A short hash that two longer entries extend stays a separate entry.

## Statistics

Table `LinkStats`, 32 entries (`MAX_LINK_STATS`), RAM only (about 1 KB), emptied on reboot. The
legacy neighbor table is not touched.

| FIELD | TYPE | |
|---|---|---|
| key | 4 bytes | key prefix (resolved) or the hash as heard, zero-padded |
| kind | u8 | bits 0-1: hash width − 1 (unresolved); bit 2: resolved; bit 3: from adverts only so far |
| W | float | sample weight, exponentially aged |
| mean | float | SNR, dB, weighted |
| S | float | weighted sum of squares about the mean |
| rssi | float | RSSI, dBm, weighted mean (adverts carry no RSSI here) |
| t_last | u32 | RTC time of the last sample |
| n | u16 | samples ever, saturating |
| echoes | u16 | of those, flood copies naming this repeater just before the neighbor, saturating |

Each sample x at time t, half-life H = 48 h:

```
d     = 2^-((t - t_last) / H)
W'    = W·d + 1
mean' = mean + (x - mean) / W'
S'    = S·d + (x - mean)(x - mean')      # West's incremental weighted variance
sd    = sqrt(S' / W')
```

W is then roughly "the number of recent packets": each one adds 1, and all of it halves every
48 hours. When the table is full, a new neighbor replaces the entry with the lowest weight aged to
now. Pooling two entries: both aged to now, W = W₁ + W₂, the weighted mean, and S = S₁ + S₂ +
W₁W₂/W · (mean₁ − mean₂)².

Ages are differences of the repeater's clock. Setting the clock after samples were taken shifts them:
a jump forward ages the whole table at once (set the clock before, or `linkstats clear` after).

## PCES Server Request

Link-stats requests use an anonymous request (PAYLOAD_TYPE_ANON_REQ, sub-type 0x1C). This is the same
packet type a client logs in with: the first data byte is either a password (a login) or, below 0x20,
a query sub-type. Stock firmware answers regions (0x01), owner (0x02) and clock (0x03) queries this
way, with no login and no ACL slot. 

Its sub-type must be below `0x20` and stock firmware uses `0x01`–`0x03`. Therefore,

**`0x1C` = `ANON_REQ_TYPE_LINK_STATS`** (provisional).

It is answered only when it arrived **direct**, and only while the rate limiting `anon_limiter` allows it
(4 per 3 minutes, shared with the other anonymous requests). A flood request gets no answer, so no
one can make a repeater answer by flood.

Data sequencing after MeshCore's 4-byte timestamp:

```
[0x1C][reply_path_len][reply_path…][version = 1][offset u8][count u8][prefix_len u8]
```

- `reply_path_len`, `reply_path`: as in the stock anonymous requests (path-length encoding: bits
  0-5 hop count, bits 6-7 hash size − 1). The answer goes back on it, direct.
- `offset`, `count`: the entries wanted, sorted by W (aged to now), highest first.
- `prefix_len`: key bytes per entry, 1 to 4.

## Repeater Reply

`PAYLOAD_TYPE_RESPONSE`, direct on the reply path, little-endian:

```
[tag u32][clock u32][version = 1][flags u8][noise floor int8 dBm][half-life h u8]
[uptime h u16][entries total u8][offset u8][count u8]          17 bytes
+ count × [key prefix_len bytes][kind u8][W×4 u16][mean×4 int8][sd×4 u8][rssi int8 dBm]
          [age min u16][n u16]                                  prefix_len + 10 bytes
+ count × [echoes u16], only with flags bit 2                   2 bytes
```

- `tag`: the request's timestamp, as in the stock answers.
- `W` aged to the moment of the answer, × 4, saturating at 65535. `rssi` −128: none yet.
- `flags`: bit 0, link stats on (always 1 in an answer); bit 1, the table has been full; bit 2,
  each entry's echo count follows the entries, in the same order (this firmware always sets it).
- `echoes`: of the entry's `n`, the flood copies whose path names this repeater just before the
  neighbor (the neighbor relayed this repeater's own copy back to it), saturating. A requester that
  doesn't know bit 2 reads the entries as before and ignores the bytes after them.
- A response carries at most 160 bytes, so that it fits one companion frame at the requester (176
  bytes: a 2-byte push header, then the answer padded to 16-byte cipher blocks): 10 entries with
  4-byte prefixes, 11 with 2-byte ones; with the echo counts 8 and 10. A full table (32 entries)
  takes 3 or 4 requests (`offset`): page on by the entries received.

## Advert Marker

With link stats on, the repeater's adverts carry FEATURE 1 bytes. Stock firmware parses and 
skips it. The PCES marker family is `0xC5xx`:

| FEATURE 1 | MEANING |
|---|---|
| `0xC500` family | PCES |
| `f & 0x0001` | room server answers slash commands (Commsol rooms) |
| `f & 0x0002` | a PCES server |
| `f & 0x0004` | answers the link-stats request (this document) |
| `f & 0x0008` | answers the channel-load request (`load_protocol_spec.md`) |
| `f & 0x0010` | answers firmware-update requests (`ota_protocol_spec.md`) |
| `f & 0x0020` | a standby repeater, now standing by: relaying no floods (`standby_protocol_spec.md`) |

This firmware sets `0xC504` (link stats), `0xC508` (load) or `0xC50C` (both).

## CLI Admin Commands

`get/set pces.linkstats`, `linkstats [N]` and `linkstats clear`: how to use them and read the table is in
[`link-stats_using.md`](link-stats_using.md).

## Requester Rules

What a client (e.g., PCES server) asking for this data should do:

- Only ask repeaters whose adverts carry the `0x0004` bit.
- Send **direct** only, over a known route; never flood the request (it would not be answered,
  and floods cost every repeater airtime).
- At most once a day per repeater for a full table, pages a minute apart; keep the total request
  rate low (guidance: at most 6 an hour, shared with the load requests).
- Copies of one packet heard a few seconds apart are not independent samples: cap how much W counts.

## Open Development Questions

- 32 entries: enough for a hilltop repeater?
- Reboots empty the table; saving it would wear the flash, so not in v1.
