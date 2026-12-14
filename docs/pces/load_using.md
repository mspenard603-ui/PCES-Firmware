# Understanding Channel Load on a Repeater

## Overview

A repeater running PCES firmware keeps a history of how busy it and its radio channel are: how much it
transmits, how much it decodes, how often the channel is occupied, and how full its transmit queue is. 
Moreover, it keeps these statistics as averages over various time windows, e.g., 1 min, 15 min, 1 hr, 24 hrs.
The admin CLI command `load` shows that history. It sends nothing on air: it only reads counters the
repeater keeps anyway.

The full specification is found here: [`load_protocol_spec.md`](load_protocol_spec.md).

## 1. Check It Is On

Channel load is **on by default**.

```
get pces.load
> on
```

To turn it off (no sampling, no answers to PCES servers, its advert marker bit cleared from the next
advert): `set pces.load off`. Turning it off also empties the history.

## 2. Example Output

Log in as admin (remotely or over USB) and send the `load` CLI command. An example from a repeater that had been running
for 19 minutes:

```
load % tx/rx/busy q
1m 3.1/9.8/16.7 0.1/1
15m 3.2/6.6/19.2 0.1/2
1h(19) 2.8/5.8/17.6 0.1/2
```

The first line is the legend. Each line after it is one **time window**, then four figures:

| Field | Example | Meaning |
|---|---|---|
| window | `1m` | the period the line covers, ending at the last complete minute (or hour) |
| tx | `3.1` | % of the window this repeater spent **transmitting** |
| rx | `9.8` | % of the window spent **receiving packets it decoded** |
| busy | `16.7` | % of the time it was listening that the **channel was occupied** by anything (signal more than 6 dB over the noise floor) |
| q | `0.1/2` | its **transmit queue**: the average / the most packets waiting at once, read each second |

Tx and Rx percentages are percentages of the time window. Busy is the percentage of both decoded 
and non-decoded airtime when receiving. Therefore, non-decoded (due to collsions, weak signal or
interference; noise) is busy − rx. At low tx the difference is small: listening time is about (1 − tx)
of the window. To put busy on the same scale as tx and rx, multiply it by (1 − tx). For example, for the
1m line that's 16.7 % × 0.969 ≈ 16.2 % of the window, and the whole channel occupancy is tx (3.1) + that ≈ 19.3 % (see Section 3 below).

To recap the first line says: in the last minute this repeater transmitted 3.1 % of the time, decoded
packets 9.8 % of the time, heard the channel occupied 16.7 % of the time, and its queue was nearly
always empty (average 0.1, at most 1 waiting). And ~6.9% of airtime was due to noise.

### The windows

| Label | Covers |
|---|---|
| `1m` | the last complete minute |
| `15m` | the last 15 complete minutes |
| `1h` | the last 60 complete minutes |
| `24h` | the last 24 complete hours |
| `peak-Nh` | the busiest complete hour of the last day (highest busy share), N hours before the last complete one |

- **Only complete minutes and hours count.** The minute in progress is left out, so every figure covers
  a full period.
- **After a restart the history starts empty.** A window with less data than its name says so in
  brackets: `1h(19)` is 19 minutes, `24h(3h)` is 3 hours.
- **A window that would repeat the one before it is left out.** In the example, `24h` isn't shown: after
  19 minutes it would be the same 19 minutes as `1h(19)`. `peak` appears once two complete hours are kept.
- In the first minute after a restart there is nothing yet: the reply ends with
  `(first minute not complete)`.
- Stats start at boot time. Therefore, `peak-2h` would mean ~2-3hours ago depending on what minute the repeater started.

## 3. What the Numbers Tell You Together

**tx, rx and busy don't add up.** They overlap:

- **rx is mostly inside busy.** A packet being decoded raises the signal level, so that time is also
  counted as busy. (Only weak packets, at an SNR under about +5 dB, are decoded without counting as busy.)
- **tx is never inside busy.** Busy is only sampled while the radio is listening, so the repeater's own
  transmissions are never counted as busy, and **busy is a share of *listening* time, not of all time**.

The time the channel was occupied, as this repeater experiences it, is about:

```
occupied ≈ tx + max(busy, rx) × (1 − tx)
```

For the `1m` line: 3.1 + 16.7 × (1 − 0.031) ≈ **19.3 %**. Not 3.1 + 9.8 + 16.7 = 29.6 %, which would
count the decoded packets twice.

It is a lower bound: A channel counts as busy when a signal lifts the RSSI by 6dB above the noise floor.
Therefore, signals under the 6 dB threshold, which LoRa can still decode, aren't counted as busy.
At SF7 the SX1262 can decode down to an SNR of about −7.5 dB. To count as busy, a signal has to lift the
RSSI 6 dB over the noise floor, which needs an SNR of about +4.75 dB. The difference is a band of about
12 dB in which packets decode but aren't counted as busy.

**busy − rx is traffic it couldn't decode.** In the example, 16.7 − 9.8 ≈ 7 % of the listening time had
something on the channel that this repeater didn't decode: collisions, packets too weak or damaged to
decode, LoRa traffic on other settings, or interference from another system. Interference shows as busy
with little rx.

**What busy means for packets getting through.** LoRa behaves roughly like ALOHA: the share of packets
that get through without a collision falls as the channel fills (about e<sup>−2G</sup>, G the offered
load). A busy channel loses packets to collisions even over strong links.

**The queue.** An average near 0 and a maximum of 1 or 2 is normal: packets leave as fast as they arrive.
An average that stays above 1, or a maximum that keeps climbing, means the repeater can't send as fast as
it is asked to: its airtime budget (`af`) or a busy channel holds packets back.

## 4. More Detail over USB

Typed at the USB serial console, `load` prints a fuller line per window, plus a header. For example (the
numbers here are illustrative):

```
load: noise floor -112 dBm, busy above +6 dB, 19 min / 0 h kept, queue 0, pool 32 (31 free)
1m       tx 3.1% rx 9.8% busy 16.7% held 0.0% q 0.1/1 rx 14 tx 4 flood 11 dup 6 err 1 pool used 3 nobuf 0 qfull 0 (1 min)
```

| Field | Meaning |
|---|---|
| `noise floor` | the radio's measured noise floor; busy means more than `+6 dB` above it |
| `N min / N h kept` | how much history is kept so far |
| `queue`, `pool (free)` | packets waiting to be sent now; packet buffers in all, and free now |
| `held` | % of the window a packet was ready but the airtime budget (`af`) held it back |
| `rx`, `tx` | packets decoded and sent in the window |
| `flood`, `dup` | flood packets received, and how many of them were copies already seen |
| `err` | packets received that failed their check (damaged on the way) |
| `pool used` | the most packet buffers in use at once; equal to the pool size means it ran out |
| `nobuf` | times a buffer was needed and none was free (mostly a received packet dropped) |
| `qfull` | packets dropped because the send or receive queue was full |
| `(N min)` | the minutes this window covers |

## 5. Troubleshooting

| You see | What it means / what to do |
|---|---|
| `load off (set pces.load on)` | channel load is off: `set pces.load on` |
| `(first minute not complete)` | just restarted, or the history was just cleared: wait a minute |
| busy shows `-` | busy isn't being sampled: power saving is on (`powersaving on`: the readings would be biased, so none are taken), or the noise floor isn't calibrated yet. tx, rx and the queue are still exact |
| busy far above rx for long periods | traffic it can't decode, or interference: check the antenna and what else uses the frequency |
| queue average above 1, or `held` high (USB) | the repeater is asked to send more than its airtime budget allows |
| `nobuf` or `qfull` above 0 (USB) | received packets were dropped for lack of buffers: a busy hub may need a build with a larger packet pool (`-D PACKET_POOL_SIZE=64`) |

To start the history again, for example before a test: `load clear`.

## CLI

| Command | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | channel load on or off. Default **on**; off also empties the history |
| `load` | the history: tx / rx / busy % and the queue, per window (more detail over USB) |
| `load clear` | empty the history |

Related: `get pces.reserve.load` shows the airtime reserve's own one-minute figures, own TX and
own TX plus decoded packets ([`airtime-reserve_using.md`](airtime-reserve_using.md)). It doesn't use
busy, so it doesn't count traffic the repeater couldn't decode.
