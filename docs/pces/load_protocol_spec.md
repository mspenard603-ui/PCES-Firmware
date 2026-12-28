# PCES Channel Load (version 1)

A repeater running this firmware keeps a history of how busy it and its channel are: its own TX
airtime, the airtime of packets it decodes, how often the channel is busy, its TX queue and packet
counts, per minute for the last hour and per hour for the last day. This provides important
congestion information. Anyone can read it with one small anonymous request. It sends nothing on
its own.

This firmware is based on MeshCore v1.18.0 simple_repeater; 'stock' here is in reference to this.
The added PCES request type 0x1D is provisional until MeshCore allocates one.

## Why

PCES picks best paths by link quality. A path over strong links through a repeater whose channel is
busy still loses packets to collisions and waits: LoRa behaves roughly like ALOHA, where the share
of packets that get through falls as e<sup>−2G</sup> with offered load G. PCES can't make other nodes
send less, but it can route around busy repeaters and hold its own traffic back where and when the
channel is busy.

Stock MeshCore counts much of this already (the status response: airtime totals, packet counts,
flood dups, TX queue length), but only after a login, only as totals since boot (a rate needs 
two polls), and without how busy the **channel** is: RX airtime counts decoded packets only, not 
collisions, packets too weak to decode, or other users of the frequency.

This provides three important aspects to a mesh as a public good: 
1. It provides mesh ops with numeric scores on how well various repeaters are doing
2. Reduces flood packets
3. Improves transmission and Ack success rates for clients

## Measurements

Measurements take place in `src/helpers/LoadStats.{h,cpp}`, fed from `MyMesh::sampleLoad()` in the main loop:

| | HOW | FROM |
|---|---|---|
| TX share | own transmit airtime | `Dispatcher::getTotalAirTime()` differences |
| RX share | airtime of decoded packets (estimated from their length) | `getReceiveAirTime()` |
| RX failed share | airtime of packets that failed their CRC, estimated from the length in their LoRa header (which has its own check, so it was intact); a packet whose header was damaged has no known length and isn't counted | `RadioLibWrapper::getRecvErrorAirTime()` |
| busy share | RSSI read 20 times a second while receiving; busy above noise floor + 6 dB | `getCurrentRSSI()`, `getNoiseFloor()` |
| held share | seconds with a packet ready while the airtime budget (`airtime_factor`) holds it back | `getOutboundCount()`, `getRemainingTxBudget()` |
| queue | TX queue length each second: average and maximum | `getOutboundTotal()` |
| counts | packets decoded, sent, flood received, flood dups, receive errors | radio driver, Dispatcher, `SimpleMeshTables` |

- Busy is sampled only while the radio is receiving (so its own TX never counts as busy) and only
  once the noise floor is calibrated.
- A packet only lifts the measured RSSI by 6 dB once its SNR is about +5 dB or better, so weaker
  packets aren't counted as busy. Packets the radio actually decodes are still counted, in the RX
  share. Busy is a lower bound on channel occupancy. (RSSI rises by 10·log10(1 + 10<sup>SNR/10</sup>) dB.)
- Interference (another system, a noisy neighbor) shows as busy without RX.
- Occupied ≈ tx + max(busy, rx) × (1 − tx)

## Battery Consumption

No wake-ups, timers or transmissions are added; sampling runs inside the existing main loop.

- `powersaving off` (the default): the MCU loops continuously and the radio receives continuously
  anyway. The 20 RSSI reads a second needed for busy_share are about 1 ms of SPI work per second.
- `powersaving on`: the MCU sleeps between radio events, so the loop runs mostly right after a
  packet; busy samples would be biased high, and sampling on a timer would add wake-ups. Busy is
  therefore **not sampled** (busy `0xFFFF`, flag bit 3). TX, RX, held, queue and counts come from
  counters and stay exact.

## Statistical History

The repeater keeps load figures for two time scales:
- Per minute, last hour: 60 buckets, one per minute.
- Per hour, last day: 24 buckets, one per hour.

Each bucket holds totals for its period: TX and RX airtime, busy samples, packet counts (received,
sent, flood, duplicates, errors), TX queue length and the time held by the airtime budget. Only
finished buckets are reported. The minute or hour still in progress is left out, so every figure
covers a full period.

The history takes about 3.4 KB of RAM. It is lost on a reboot, and 'load clear' command empties it.

How the counts are taken: the firmware already keeps running totals (packets received, airtime 
and so on) that count up from boot. Once a second, load stats reads those totals and adds the 
increase since the last reading to the current bucket. The first reading after start has nothing
to compare with, so it is only stored as the starting point. Everything counted before that
moment stays out of the history.

## PCES Server Request

Load requests use an anonymous request (PAYLOAD_TYPE_ANON_REQ, sub-type 0x1D). This is the same
packet type a client logs in with: the first data byte is either a password (a login) or, below
0x20, a query sub-type. Stock firmware answers regions (0x01), owner (0x02) and clock (0x03)
queries this way, with no login and no ACL slot. 

Its sub-type must be below `0x20` and stock firmware uses `0x01`–`0x03`. Therefore,

**`0x1D` = `ANON_REQ_TYPE_LOAD`** (provisional).

It is answered only when it arrived **direct**, and only while the rate limiting `anon_limiter` allows it
(4 per 3 minutes, shared with the other anonymous requests). A flood request gets no answer, so no
one can make a repeater answer by flood.

Data sequencing after MeshCore's 4-byte timestamp:
```
[0x1D][reply_path_len][reply_path…][version = 1, 2 or 3]
```
Version 1 is load stats; whereas,
Version 2 asks for packet pool stats to be appended (below), and
version 3 for the failed-RX shares after those (below). A repeater without the version asked for ignores the request:
ask the newest, then step down.

## Repeater Reply
The reply's version byte is the version asked for. 

**(Version 1: load stats)**

`PAYLOAD_TYPE_RESPONSE`, direct on the reply path, little-endian, 128 bytes:

```
[tag u32][clock u32][version = 1][flags u8][noise floor int8 dBm][busy threshold dB u8]
[airtime factor ×10 u8][uptime h u16][queue now u8][pool free u8][peak ago h u8]     18 bytes
+ 5 × window: 1 min, 15 min, 1 h, 24 h, busiest hour                                5 × 22 bytes
window = [covered min u16][tx ‰ u16][rx ‰ u16][busy ‰ u16][held ‰ u16]
         [rx pkts u16][tx pkts u16][flood rx u16][flood dups u16][rx errors u16]
         [queue avg ×10 u8][queue max u8]
```

- `flags`:
  - bit 0, load on (always 1 in an answer)
  - bit 1, busy sampling active (noise floor calibrated, power saving off) 
  - bit 2, listen-before-talk on (interference threshold > 0 or CAD), i.e. it waits while the channel is busy
  - bit 3, power saving on (busy not sampled)
- A window covers only complete minutes or hours; `covered min` says how many (after a reboot the
  15 min window may cover 3). An empty window is all zero with busy `0xFFFF`; busy `0xFFFF` also
  means no sample was taken.
- Counts are totals in the window, saturating at 65535: rate = count / covered.
- Busiest hour: the complete hour of the last 24 with the highest busy share, `peak ago h` hours
  before the last complete one (`0xFF`: none yet).
- `pool free`: free packet buffers; 0 means received packets are being dropped.

**(Version 2: packet pool stats)**

Version 2 appends 16 bytes (144 in all):

```
[pool size u8][most in use, last hour u8][most in use, last 24 h u8][reserved u8 = 0]
[no free buffer: 1 min u16][15 min u16][1 h u16][24 h u16][busiest hour u16]
[queue full, 24 h u16]
```

- A repeater's TX pool holds every packet the repeater has received and not yet handled, has queued to
  send, or is building. Stock MeshCore makes 32 (`PACKET_POOL_SIZE`, a build flag in this
  firmware: `-D PACKET_POOL_SIZE=64`). The buffers come from the heap at start, about 260 bytes
  each, so they don't show in the build's RAM figure.
- `most in use`: the highest number of buffers in use at once, read each second from the pool's
  low-water mark. Equal to the pool size: it ran dry.
- `no free buffer`: times a buffer was asked for and none was free. Mostly a received packet
  dropped as it arrived (stock MeshCore drops it with a debug print only); also one of the
  repeater's own packets not made (`ERR_EVENT_FULL`).
- `queue full`: packets dropped because the send or receive queue was full.
- Counts saturate at 65535; a window with no data reads 0 (its `covered min` in the window says so).

**(Version 3: failed RX)**

Version 3 appends 10 bytes after version 2's (154 in all, inside the 160 a requester's companion frame carries):

```
[rx failed ‰: 1 min u16][15 min u16][1 h u16][24 h u16][busiest hour u16]
```

- The airtime of packets that failed their CRC, as a share of the window (as tx and rx are). The
  length comes from the packet's LoRa header, which has its own check: a CRC failure leaves it intact.
  Packets whose header was damaged are counted in `rx errors` but have no known length, so they are
  not in this share: it is a lower bound.
- With it, tx + rx + rx failed is the airtime of LoRa packets on the channel that this repeater
  transmitted or started to receive (decoded or not), as a share of the window.
- An empty window reads 0.

## Advert Marker


With link stats on, the repeater's adverts carry FEATURE_1 bytes. Stock firmware parses and skips
it. The PCES marker family is `0xC5xx` (see also `link-stats_protocol_spec.md`). FEATURE_1 bit `0x0008` signals
this repeater answers load requests. With link stats as well the advert would be: `0xC50C`.

## CLI Admin Commands

| COMMAND | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | default on. Off: no sampling, no answers, no marker bit (from the next advert). Saved with `pces.linkstats` in `/pces_ls` |
| `load` | `tx/rx/busy` % and queue `avg/max` for `1m` `15m` `1h` `24h` and `peak-Nh`. A window shorter than its name says what it covers (`15m(4)`, `24h(3h)`); one that would repeat the window before it is left out; `peak` from 2 complete hours. Over USB serial each line also has `rxfail`, held, the counts and the pool |
| `load clear` | empty the history |

Over USB serial, `load` also prints the noise floor, the held share and the packet counts.

## Requester rules
What a client (e.g., PCES server) asking for this data should do:
- Only ask repeaters whose adverts carry the `0x0008` bit.
- Direct only, over a known route; never flood the request.
- At most once an hour per repeater; keep the total low (guidance: at most 6 requests an hour,
  shared with link stats). The answer holds a day of hourly history, so hourly pulls give a daily
  profile.

## Open questions

- Is 6 dB the right threshold? 
- 20 samples a second suits packets of ~100 ms and up (SF7 / 62.5 kHz); faster settings may need more.
